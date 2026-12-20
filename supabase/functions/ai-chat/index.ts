import {
  corsHeaders,
  errorResponse,
  jsonResponse,
} from "../_shared/http.ts";

const maxMessageChars = 4000;
const maxMessages = 20;

function valueAt(value: unknown, ...path: (string | number)[]): unknown {
  let current = value;
  for (const part of path) {
    if (typeof part === "number") {
      if (!Array.isArray(current)) return undefined;
      current = current[part];
    } else {
      if (typeof current !== "object" || current === null || !(part in current)) {
        return undefined;
      }
      current = (current as Record<string, unknown>)[part];
    }
  }
  return current;
}

async function requestProvider(
  name: string,
  url: string,
  init: RequestInit,
  contentPaths: (string | number)[][],
  failures: string[],
): Promise<string | undefined> {
  try {
    const response = await fetch(url, init);
    if (!response.ok) {
      const text = await response.text().catch(() => "");
      const short = text.length > 180 ? `${text.slice(0, 180)}...` : text;
      failures.push(`${name}: HTTP ${response.status}${short ? ` - ${short}` : ""}`);
      console.error(`AI provider ${name} returned HTTP ${response.status}: ${text}`);
      return undefined;
    }

    const result: unknown = await response.json();
    for (const path of contentPaths) {
      const content = valueAt(result, ...path);
      if (typeof content === "string" && content.trim()) return content;
    }
    failures.push(`${name}: empty response`);
    console.error(`AI provider ${name} returned no text.`);
  } catch {
    failures.push(`${name}: network error`);
    console.error(`AI provider ${name} request failed.`);
  }
  return undefined;
}

type QuotaResult = { ok: true } | { ok: false; reason: string };

async function consumeQuota(request: Request): Promise<QuotaResult> {
  const serviceKey = Deno.env.get("SUPABASE_SERVICE_ROLE_KEY");
  const supabaseUrl = Deno.env.get("SUPABASE_URL")?.replace(/\/+$/, "");
  if (!serviceKey || !supabaseUrl) {
    // Fail-open if service credentials are not set so free AI still works.
    return { ok: true };
  }

  // Prefer per-client header or auth token hash, then IP, so users don't collide on a shared bucket.
  const clientHeader = request.headers.get("x-client-id")?.trim();
  const authHeader = request.headers.get("authorization")?.trim();
  const ip = request.headers.get("cf-connecting-ip") ??
    request.headers.get("x-real-ip") ??
    request.headers.get("x-forwarded-for")?.split(",")[0]?.trim();

  const identity = clientHeader || (authHeader ? authHeader.slice(-24) : "") || ip;
  if (!identity) {
    return { ok: true };
  }

  const digest = await crypto.subtle.digest(
    "SHA-256",
    new TextEncoder().encode(`${serviceKey}:${identity}`),
  );
  const clientHash = Array.from(new Uint8Array(digest))
    .map((byte) => byte.toString(16).padStart(2, "0"))
    .join("");

  let response: Response;
  try {
    response = await fetch(`${supabaseUrl}/rest/v1/rpc/consume_ai_chat_quota`, {
      method: "POST",
      headers: {
        Authorization: `Bearer ${serviceKey}`,
        apikey: serviceKey,
        "Content-Type": "application/json",
      },
      body: JSON.stringify({ p_client_hash: clientHash }),
    });
  } catch {
    // Fail-open on transient DB network errors.
    return { ok: true };
  }

  if (!response.ok) {
    const text = await response.text().catch(() => "");
    console.warn(`consume_ai_chat_quota RPC skipped: HTTP ${response.status} ${text}`);
    return { ok: true };
  }

  const allowed = await response.json();
  if (allowed !== true) {
    return { ok: false, reason: "You're sending messages too quickly. Please wait a moment and try again." };
  }
  return { ok: true };
}

Deno.serve(async (request: Request) => {
  if (request.method === "OPTIONS") {
    return new Response("ok", { headers: corsHeaders });
  }
  if (request.method !== "POST") return errorResponse("Method not allowed", 405);

  try {
    const quota = await consumeQuota(request);
    if (!quota.ok) {
      return errorResponse(quota.reason, 429);
    }

    const body = await request.json();
    if (
      typeof body !== "object" ||
      body === null ||
      !("messages" in body) ||
      !Array.isArray(body.messages) ||
      body.messages.length === 0 ||
      body.messages.length > maxMessages
    ) {
      return errorResponse(`messages must contain 1-${maxMessages} entries.`, 400);
    }

    const messages = body.messages.map((message: unknown) => {
      if (
        typeof message !== "object" ||
        message === null ||
        !("role" in message) ||
        !("content" in message) ||
        (message.role !== "user" && message.role !== "assistant") ||
        typeof message.content !== "string" ||
        message.content.length === 0 ||
        message.content.length > maxMessageChars
      ) {
        throw new Error("Each message must have a valid role and content.");
      }
      return { role: message.role, content: message.content };
    });

    const requestedAgent =
      typeof body === "object" && body !== null && "agent" in body && typeof body.agent === "string"
        ? body.agent.toLowerCase()
        : "auto";

    const providerMessages = [
      {
        role: "system",
        content: "You are a helpful assistant inside the Image Overlay Geometry Dash mod. Keep responses concise, helpful, and safe.",
      },
      ...messages,
    ];

    let content: string | undefined;
    const failures: string[] = [];
    const want = (name: string) => requestedAgent === "auto" || requestedAgent === name;

    const openRouterKey = Deno.env.get("OPENROUTER_API_KEY");
    if (!content && openRouterKey && want("openrouter")) {
      const orModel = Deno.env.get("OPENROUTER_MODEL") || "nvidia/nemotron-3.5-lightning:free";
      content = await requestProvider(
        "OpenRouter",
        "https://openrouter.ai/api/v1/chat/completions",
        {
          method: "POST",
          headers: {
            Authorization: `Bearer ${openRouterKey}`,
            "Content-Type": "application/json",
            "HTTP-Referer": "https://awpbirjvqknyfoqdmpxt.supabase.co/functions/v1/website",
            "X-Title": "Image Overlay",
          },
          body: JSON.stringify({
            model: orModel,
            max_tokens: 1024,
            messages: providerMessages,
          }),
        },
        [["choices", 0, "message", "content"]],
        failures,
      );
    }

    if (!content && want("groq")) {
      const groqKey = Deno.env.get("GROQ_API_KEY");
      if (groqKey) {
        content = await requestProvider(
          "Groq",
          "https://api.groq.com/openai/v1/chat/completions",
          {
            method: "POST",
            headers: {
              Authorization: `Bearer ${groqKey}`,
              "Content-Type": "application/json",
            },
            body: JSON.stringify({
              model: Deno.env.get("GROQ_MODEL") || "openai/gpt-oss-120b",
              max_tokens: 1024,
              messages: providerMessages,
            }),
          },
          [["choices", 0, "message", "content"]],
          failures,
        );
      }
    }

    if (!content && want("gemini")) {
      const googleKey = Deno.env.get("GOOGLE_API_KEY");
      if (googleKey) {
        const model = Deno.env.get("GOOGLE_MODEL") || "gemini-3.6-flash";
        content = await requestProvider(
          "Google",
          `https://generativelanguage.googleapis.com/v1beta/models/${model}:generateContent?key=${encodeURIComponent(googleKey)}`,
          {
            method: "POST",
            headers: { "Content-Type": "application/json" },
            body: JSON.stringify({
              contents: providerMessages
                .filter((message) => message.role !== "system")
                .map((message) => ({
                  role: message.role === "assistant" ? "model" : "user",
                  parts: [{ text: message.content }],
                })),
              systemInstruction: {
                parts: [{ text: providerMessages[0].content }],
              },
            }),
          },
          [["candidates", 0, "content", "parts", 0, "text"]],
          failures,
        );
      }
    }

    if (!content && want("mistral")) {
      const mistralKey = Deno.env.get("MISTRAL_API_KEY");
      if (mistralKey) {
        content = await requestProvider(
          "Mistral",
          "https://api.mistral.ai/v1/chat/completions",
          {
            method: "POST",
            headers: {
              Authorization: `Bearer ${mistralKey}`,
              "Content-Type": "application/json",
            },
            body: JSON.stringify({
              model: Deno.env.get("MISTRAL_MODEL") || "mistral-small-latest",
              max_tokens: 1024,
              messages: providerMessages,
            }),
          },
          [["choices", 0, "message", "content"]],
          failures,
        );
      }
    }

    // Free keyless fallback via AI Horde text generation (no IP rate-limit wall)
    if (!content) {
      try {
        const chatPrompt = providerMessages
          .map((m) => `${m.role === "system" ? "System" : m.role === "assistant" ? "Assistant" : "User"}: ${m.content}`)
          .join("\n") + "\nAssistant:";
        const submit = await fetch("https://aihorde.net/api/v2/generate/text/async", {
          method: "POST",
          headers: {
            "Content-Type": "application/json",
            apikey: "0000000000",
            "Client-Agent": "ImageOverlay:1.4:mimiixann",
          },
          body: JSON.stringify({
            prompt: chatPrompt,
            params: { max_length: 256, max_context_length: 2048, temperature: 0.7 },
          }),
        });
        if (submit.ok) {
          const { id } = await submit.json();
          if (id) {
            for (let attempt = 0; attempt < 18; attempt++) {
              await new Promise((r) => setTimeout(r, 1200));
              const statusRes = await fetch(`https://aihorde.net/api/v2/generate/text/status/${id}`);
              if (!statusRes.ok) continue;
              const statusData = await statusRes.json();
              if (statusData.done && Array.isArray(statusData.generations) && statusData.generations[0]?.text) {
                content = String(statusData.generations[0].text).trim();
                break;
              }
            }
          }
        } else {
          failures.push(`AIHorde: HTTP ${submit.status}`);
        }
      } catch {
        failures.push("AIHorde: network error");
      }
    }

    if (!content) {
      const diagnostics = failures.length
        ? ` Provider results: ${failures.join("; ")}.`
        : " No AI provider is configured.";
      return errorResponse(`AI could not respond.${diagnostics}`, 502);
    }
    return jsonResponse({ content });
  } catch (error) {
    if (error instanceof SyntaxError) return errorResponse("Request body must be valid JSON.", 400);
    if (error instanceof Error && error.message.startsWith("Each message")) {
      return errorResponse(error.message, 400);
    }
    return errorResponse("Unable to reach the free AI provider.", 502);
  }
});
