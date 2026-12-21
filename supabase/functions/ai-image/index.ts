import { corsHeaders, errorResponse } from "../_shared/http.ts";

type Quality = "fast" | "balanced" | "best";

const CF_ACCOUNT = Deno.env.get("CLOUDFLARE_ACCOUNT_ID");
const CF_TOKEN = Deno.env.get("CLOUDFLARE_API_TOKEN");

// Bisa diganti tanpa ubah kode: supabase secrets set CF_MODEL_BEST=...
const MODELS: Record<Quality, string> = {
  fast: Deno.env.get("CF_MODEL_FAST") ?? "@cf/bytedance/stable-diffusion-xl-lightning",
  balanced: Deno.env.get("CF_MODEL_BALANCED") ?? "@cf/black-forest-labs/flux-1-schnell",
  best: Deno.env.get("CF_MODEL_BEST") ?? "@cf/black-forest-labs/flux-2-dev",
};

// Urutan cadangan kalau model gagal.
const FALLBACK_ORDER: Record<Quality, Quality[]> = {
  best: ["best", "balanced", "fast"],
  balanced: ["balanced", "fast"],
  fast: ["fast", "balanced"],
};

const NEGATIVE = "blurry, lowres, ugly, deformed, watermark, text, signature";

// ---- Pembatas sederhana per IP (best effort, melindungi jatah gratis) ----
const hits = new Map<string, number[]>();
function rateLimited(ip: string): boolean {
  const now = Date.now();
  const recent = (hits.get(ip) ?? []).filter((t) => now - t < 60_000);
  if (recent.length >= 8) {
    hits.set(ip, recent);
    return true;
  }
  recent.push(now);
  hits.set(ip, recent);
  return false;
}

function sniffType(b: Uint8Array): string {
  if (b[0] === 0x89 && b[1] === 0x50) return "image/png";
  if (b[0] === 0xff && b[1] === 0xd8) return "image/jpeg";
  if (b[0] === 0x52 && b[1] === 0x49 && b[2] === 0x46) return "image/webp";
  return "image/png";
}

async function runCloudflare(
  model: string,
  prompt: string,
  size: number,
): Promise<{ bytes: Uint8Array; type: string }> {
  const url = `https://api.cloudflare.com/client/v4/accounts/${CF_ACCOUNT}/ai/run/${model}`;
  const headers: Record<string, string> = { Authorization: `Bearer ${CF_TOKEN}` };
  let body: BodyInit;

  if (model.includes("flux-2")) {
    // FLUX.2 memakai multipart/form-data
    const form = new FormData();
    form.append("prompt", prompt);
    form.append("width", String(size));
    form.append("height", String(size));
    body = form;
  } else if (model.includes("flux-1-schnell")) {
    headers["Content-Type"] = "application/json";
    body = JSON.stringify({ prompt, steps: 8 });
  } else {
    headers["Content-Type"] = "application/json";
    body = JSON.stringify({
      prompt,
      negative_prompt: NEGATIVE,
      width: size,
      height: size,
      num_steps: 6,
      guidance: 1.5,
    });
  }

  const res = await fetch(url, {
    method: "POST",
    headers,
    body,
    signal: AbortSignal.timeout(45_000),
  });
  if (!res.ok) {
    const txt = await res.text().catch(() => "");
    throw new Error(`Cloudflare ${model} HTTP ${res.status}: ${txt.slice(0, 200)}`);
  }

  const ct = res.headers.get("content-type") ?? "";
  if (ct.startsWith("image/")) {
    const bytes = new Uint8Array(await res.arrayBuffer());
    return { bytes, type: ct };
  }
  const data = await res.json();
  const b64 = data?.result?.image ?? data?.image;
  if (typeof b64 !== "string" || b64.length < 100) {
    throw new Error(`Cloudflare ${model} tidak mengembalikan gambar.`);
  }
  const bytes = Uint8Array.from(atob(b64), (c) => c.charCodeAt(0));
  return { bytes, type: sniffType(bytes) };
}

// ---- Cadangan terakhir: Stable Horde (lambat, antre) ----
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
    const list = (await res.json()) as Array<{ name: string; count: number; queued: number; eta: number }>;
    const active = list
      .filter((m) => m.count > 0 && preferred2DModels.includes(m.name))
      .sort((a, b) => (a.eta - b.eta) || (a.queued - b.queued) || (b.count - a.count));
    if (active.length > 0) return active.slice(0, 6).map((m) => m.name);
    const fallback = list
      .filter((m) => m.count > 0)
      .sort((a, b) => (a.eta - b.eta) || (a.queued - b.queued) || (b.count - a.count))
      .slice(0, 5)
      .map((m) => m.name);
    return fallback.length > 0 ? fallback : preferred2DModels.slice(0, 4);
  } catch {
    return preferred2DModels.slice(0, 4);
  }
}

async function runHorde(prompt: string): Promise<{ bytes: Uint8Array; type: string } | null> {
  const models = await pickActive2DModels();
  const submitRes = await fetch("https://stablehorde.net/api/v2/generate/async", {
    method: "POST",
    headers: {
      "Content-Type": "application/json",
      apikey: "0000000000",
      "Client-Agent": "ImageOverlay:1.5:mimiixann",
    },
    body: JSON.stringify({
      prompt: `${prompt} ### ${NEGATIVE}`,
      params: { width: 512, height: 512, steps: 16, cfg_scale: 7.0, sampler_name: "k_euler_a", n: 1 },
      nsfw: false,
      censor_nsfw: true,
      models,
      r2: true,
    }),
  });
  if (!submitRes.ok) return null;
  const { id } = await submitRes.json();
  if (!id) return null;

  for (let attempt = 0; attempt < 30; attempt++) {
    await new Promise((r) => setTimeout(r, 1500));
    const checkRes = await fetch(`https://stablehorde.net/api/v2/generate/check/${id}`);
    if (!checkRes.ok) continue;
    const check = await checkRes.json();
    if (check.faulted) return null;
    if (!check.done) continue;
    const statusRes = await fetch(`https://stablehorde.net/api/v2/generate/status/${id}`);
    if (!statusRes.ok) return null;
    const status = await statusRes.json();
    const imgUrl = status?.generations?.[0]?.img;
    if (typeof imgUrl !== "string" || !imgUrl.startsWith("http")) return null;
    const imgRes = await fetch(imgUrl);
    if (!imgRes.ok) return null;
    return {
      bytes: new Uint8Array(await imgRes.arrayBuffer()),
      type: imgRes.headers.get("content-type") || "image/webp",
    };
  }
  return null;
}

Deno.serve(async (request: Request) => {
  if (request.method === "OPTIONS") {
    return new Response("ok", { headers: corsHeaders });
  }
  if (request.method !== "POST") return errorResponse("Method not allowed", 405);

  try {
    const ip = request.headers.get("cf-connecting-ip") ??
      request.headers.get("x-real-ip") ??
      request.headers.get("x-forwarded-for")?.split(",")[0]?.trim() ?? "unknown";
    if (rateLimited(ip)) return errorResponse("Terlalu banyak permintaan. Coba lagi sebentar.", 429);

    const body = await request.json();
    const rawPrompt = typeof body?.prompt === "string" ? body.prompt.trim().slice(0, 600) : "";
    if (!rawPrompt) return errorResponse("Prompt is required.", 400);

    const style = typeof body?.style === "string" ? body.style : "2d";
    const prompt = style === "2d"
      ? `${rawPrompt}, 2d cartoon illustration, vibrant cel shading, clean lineart, crisp colors, masterpiece`
      : rawPrompt;

    const q = body?.quality;
    const quality: Quality = q === "fast" || q === "best" ? q : "balanced";

    let result: { bytes: Uint8Array; type: string } | null = null;
    let usedModel = "";

    if (CF_ACCOUNT && CF_TOKEN) {
      for (const tier of FALLBACK_ORDER[quality]) {
        const model = MODELS[tier];
        try {
          result = await runCloudflare(model, prompt, tier === "fast" ? 768 : 1024);
          usedModel = model;
          break;
        } catch (err) {
          console.warn(String(err));
        }
      }
    }

    if (!result) {
      result = await runHorde(prompt);
      usedModel = "stable-horde";
    }
    if (!result) return errorResponse("Image generation failed. Try again.", 502);

    return new Response(result.bytes, {
      status: 200,
      headers: {
        ...corsHeaders,
        "Content-Type": result.type,
        "Cache-Control": "no-store",
        "X-Image-Model": usedModel,
        "Access-Control-Expose-Headers": "X-Image-Model",
      },
    });
  } catch {
    return errorResponse("Invalid request for AI image generation.", 400);
  }
});
