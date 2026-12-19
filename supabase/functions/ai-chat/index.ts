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
      failures.push(`${name}: HTTP ${response.status}`);
      console.error(`AI provider ${name} returned HTTP ${response.status}.`);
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

async function consumeQuota(request: Request): Promise<boolean> {
  const serviceKey = Deno.env.get("SUPABASE_SERVICE_ROLE_KEY");
  const supabaseUrl = Deno.env.get("SUPABASE_URL");
  const address = request.headers.get("cf-connecting-ip") ??
    request.headers.get("x-real-ip") ??
    request.headers.get("x-forwarded-for")?.split(",")[0]?.trim();
  if (!serviceKey || !supabaseUrl || !address) return false;

  const digest = await crypto.subtle.digest(
    "SHA-256",
    new TextEncoder().encode(`${serviceKey}:${address}`),
  );
  const clientHash = Array.from(new Uint8Array(digest))
    .map((byte) => byte.toString(16).padStart(2, "0"))
    .join("");

  const response = await fetch(`${supabaseUrl}/rest/v1/rpc/consume_ai_chat_quota`, {
    method: "POST",
    headers: {
      Authorization: `Bearer ${serviceKey}`,
      apikey: serviceKey,
      "Content-Type": "application/json",
    },
    body: JSON.stringify({ p_client_hash: clientHash }),
  });
  if (!response.ok) return false;
  return await response.json() === true;
}

Deno.serve(async (request: Request) => {
  if (request.method === "OPTIONS") {
    return new Response("ok", { headers: corsHeaders });
  }
  if (request.method !== "POST") return errorResponse("Method not allowed", 405);

  try {
    if (!await consumeQuota(request)) {
      return errorResponse("AI request limit reached or the service is not configured.", 429);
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

    const providerMessages = [
      {
        role: "system",
        content: "You are a helpful assistant inside the Image Overlay mod. Keep responses concise and safe.",
      },
      ...messages,
    ];

    let content: string | undefined;
    const failures: string[] = [];
    const openRouterKey = Deno.env.get("OPENROUTER_API_KEY");
    if (openRouterKey) {
      content = await requestProvider(
        "OpenRouter",
        "https://openrouter.ai/api/v1/chat/completions",
        {
          method: "POST",
          headers: {
            Authorization: `Bearer ${openRouterKey}`,
            "Content-Type": "application/json",
            "HTTP-Referer": "https://github.com/mimiixann-bit/image-overlay",
            "X-Title": "Image Overlay",
          },
          body: JSON.stringify({
            model: "openrouter/free",
            max_tokens: 1024,
            messages: providerMessages,
          }),
        },
        [["choices", 0, "message", "content"]],
        failures,
      );
    }

    if (!content) {
      const freeUrl = Deno.env.get("FREE_LLM_API_URL");
      const freeKey = Deno.env.get("FREE_LLM_API_KEY");
      if (freeUrl && freeKey) {
        content = await requestProvider(
          "FreeLLMAPI",
          freeUrl,
          {
            method: "POST",
            headers: {
              Authorization: `Bearer ${freeKey}`,
              "Content-Type": "application/json",
            },
            body: JSON.stringify({
              model: Deno.env.get("FREE_LLM_MODEL") || "free",
              max_tokens: 1024,
              messages: providerMessages,
            }),
          },
          [
            ["choices", 0, "message", "content"],
            ["response"],
            ["text"],
          ],
          failures,
        );
      }
    }

    if (!content) {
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
              model: Deno.env.get("GROQ_MODEL") || "llama-3.3-70b-versatile",
              max_tokens: 1024,
              messages: providerMessages,
            }),
          },
          [["choices", 0, "message", "content"]],
          failures,
        );
      }
    }

    if (!content) {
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

      if (!content) {
        const googleKey = Deno.env.get("GOOGLE_API_KEY");
        if (googleKey) {
          const model = Deno.env.get("GOOGLE_MODEL") || "gemini-2.0-flash";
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
