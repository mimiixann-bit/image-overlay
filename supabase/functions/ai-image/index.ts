import { corsHeaders, errorResponse } from "../_shared/http.ts";

const preferred2DModels = [
  "Mistoon Anime",
  "iCoMix",
  "ModernArt Diffusion",
  "MoonMix Fantasy",
  "FaeTastic",
  "KaynegIllustriousXL",
  "Anything Diffusion",
  "Counterfeit",
  "Deliberate",
];

async function pickActive2DModels(): Promise<string[]> {
  try {
    const res = await fetch("https://stablehorde.net/api/v2/status/models?type=image");
    if (!res.ok) return preferred2DModels.slice(0, 4);
    const list = (await res.json()) as Array<{ name: string; count: number; queued: number }>;
    const active = new Set(list.filter((m) => m.count > 0).map((m) => m.name));
    const chosen = preferred2DModels.filter((m) => active.has(m));
    if (chosen.length > 0) return chosen.slice(0, 5);
    const fallback = list
      .filter((m) => m.count > 0)
      .sort((a, b) => a.queued - b.queued)
      .slice(0, 4)
      .map((m) => m.name);
    return fallback.length > 0 ? fallback : preferred2DModels.slice(0, 4);
  } catch {
    return preferred2DModels.slice(0, 4);
  }
}

Deno.serve(async (request: Request) => {
  if (request.method === "OPTIONS") {
    return new Response("ok", { headers: corsHeaders });
  }
  if (request.method !== "POST") return errorResponse("Method not allowed", 405);

  try {
    const body = await request.json();
    const rawPrompt = typeof body?.prompt === "string" ? body.prompt.trim() : "";
    if (!rawPrompt) return errorResponse("Prompt is required.", 400);

    const style = typeof body?.style === "string" ? body.style : "2d";
    const prompt = style === "2d"
      ? `${rawPrompt}, 2d cartoon illustration, vibrant cel shading, clean lineart, crisp colors, masterpiece`
      : rawPrompt;

    const models = await pickActive2DModels();
    const submitRes = await fetch("https://stablehorde.net/api/v2/generate/async", {
      method: "POST",
      headers: {
        "Content-Type": "application/json",
        apikey: "0000000000",
        "Client-Agent": "ImageOverlay:1.4:mimiixann",
      },
      body: JSON.stringify({
        prompt: `${prompt} ### blurry, lowres, ugly, deformed, watermark, text`,
        params: {
          width: 512,
          height: 512,
          steps: 20,
          cfg_scale: 7.5,
          sampler_name: "k_euler_a",
          n: 1,
        },
        nsfw: false,
        censor_nsfw: true,
        models,
        r2: true,
      }),
    });

    if (!submitRes.ok) {
      const errTxt = await submitRes.text().catch(() => "");
      return errorResponse(`AI Horde rejected request (HTTP ${submitRes.status}): ${errTxt}`, 502);
    }

    const { id } = await submitRes.json();
    if (!id) return errorResponse("AI Horde did not return a job id.", 502);

    // Poll until image is ready (up to ~45s)
    for (let attempt = 0; attempt < 30; attempt++) {
      await new Promise((r) => setTimeout(r, 1500));
      const checkRes = await fetch(`https://stablehorde.net/api/v2/generate/check/${id}`);
      if (!checkRes.ok) continue;
      const check = await checkRes.json();
      if (check.faulted) return errorResponse("Image generation faulted on worker.", 502);
      if (!check.done) continue;

      const statusRes = await fetch(`https://stablehorde.net/api/v2/generate/status/${id}`);
      if (!statusRes.ok) return errorResponse("Could not retrieve generated image status.", 502);
      const status = await statusRes.json();
      const imgUrl = status?.generations?.[0]?.img;
      if (typeof imgUrl !== "string" || !imgUrl.startsWith("http")) {
        return errorResponse("Generated image URL missing.", 502);
      }

      const imgRes = await fetch(imgUrl);
      if (!imgRes.ok) return errorResponse("Could not download generated image.", 502);
      const bytes = await imgRes.arrayBuffer();
      const contentType = imgRes.headers.get("content-type") || "image/webp";

      return new Response(bytes, {
        status: 200,
        headers: {
          ...corsHeaders,
          "Content-Type": contentType,
          "Cache-Control": "no-store",
        },
      });
    }

    return errorResponse("Image generation timed out in queue. Try again.", 504);
  } catch {
    return errorResponse("Invalid request for AI image generation.", 400);
  }
});
