import {
  corsHeaders,
  errorResponse,
  jsonResponse,
} from "../_shared/http.ts";

const maxMessageChars = 4000;
const maxMessages = 20;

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

    let content: unknown;
    const openRouterKey = Deno.env.get("OPENROUTER_API_KEY");
    if (openRouterKey) {
      const response = await fetch("https://openrouter.ai/api/v1/chat/completions", {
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
      });
      if (response.ok) {
        const result = await response.json();
        content = result.choices?.[0]?.message?.content;
      }
    }

    if (typeof content !== "string" || content.length === 0) {
      const freeUrl = Deno.env.get("FREE_LLM_API_URL");
      const freeKey = Deno.env.get("FREE_LLM_API_KEY");
      if (freeUrl && freeKey) {
        const response = await fetch(freeUrl, {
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
        });
        if (response.ok) {
          const result = await response.json();
          content = result.choices?.[0]?.message?.content ??
            result.response ??
            result.text;
        }
      }
    }

    if (typeof content !== "string" || content.length === 0) {
      const groqKey = Deno.env.get("GROQ_API_KEY");
      if (groqKey) {
        const response = await fetch("https://api.groq.com/openai/v1/chat/completions", {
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
        });
        if (response.ok) {
          const result = await response.json();
          content = result.choices?.[0]?.message?.content;
        }
      }
    }

    if (typeof content !== "string" || content.length === 0) {
      const mistralKey = Deno.env.get("MISTRAL_API_KEY");
      if (mistralKey) {
        const response = await fetch("https://api.mistral.ai/v1/chat/completions", {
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
        });
        if (response.ok) {
          const result = await response.json();
          content = result.choices?.[0]?.message?.content;
        }
      }

      if (typeof content !== "string" || content.length === 0) {
        const googleKey = Deno.env.get("GOOGLE_API_KEY");
        if (googleKey) {
          const model = Deno.env.get("GOOGLE_MODEL") || "gemini-2.0-flash";
          const response = await fetch(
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
          );
          if (response.ok) {
            const result = await response.json();
            content = result.candidates?.[0]?.content?.parts?.[0]?.text;
          }
        }
      }
    }

    if (typeof content !== "string" || content.length === 0) {
      return errorResponse("The AI provider returned an empty response.", 502);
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
