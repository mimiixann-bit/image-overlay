import { corsHeaders, errorResponse } from "../_shared/http.ts";

// Hugging Face Inference models for each quality tier:
// - fast:     birefnet-general-lite (ZhengPeng7/BiRefNet_lite)
// - balanced: birefnet-massive      (ZhengPeng7/BiRefNet-massive)
// - precise:  birefnet-general      (ZhengPeng7/BiRefNet)
const MODEL_BY_QUALITY: Record<string, string[]> = {
  fast: ["ZhengPeng7/BiRefNet_lite"],
  balanced: ["ZhengPeng7/BiRefNet-massive", "ZhengPeng7/BiRefNet"],
  precise: ["ZhengPeng7/BiRefNet"],
};

Deno.serve(async (request: Request) => {
  if (request.method === "OPTIONS") {
    return new Response("ok", { headers: corsHeaders });
  }
  if (request.method !== "POST") return errorResponse("Method not allowed", 405);

  const hfToken = Deno.env.get("HF_API_TOKEN") || Deno.env.get("HUGGINGFACE_API_KEY");
  if (!hfToken) {
    return errorResponse(
      "HF_API_TOKEN is not configured in Supabase secrets. Set HF_API_TOKEN to use BiRefNet background removal.",
      501,
    );
  }

  const url = new URL(request.url);
  const q = (url.searchParams.get("quality") || "balanced").toLowerCase();
  const candidates = MODEL_BY_QUALITY[q] || MODEL_BY_QUALITY.balanced;

  const contentType = request.headers.get("content-type") || "image/png";
  const imageBytes = await request.arrayBuffer();
  if (imageBytes.byteLength === 0) {
    return errorResponse("Empty image payload.", 400);
  }

  const errors: string[] = [];
  for (const model of candidates) {
    try {
      const hfRes = await fetch(
        `https://router.huggingface.co/hf-inference/models/${model}`,
        {
          method: "POST",
          headers: {
            Authorization: `Bearer ${hfToken}`,
            "Content-Type": contentType,
          },
          body: imageBytes,
          signal: AbortSignal.timeout(45_000),
        },
      );
      if (!hfRes.ok) {
        const txt = await hfRes.text().catch(() => "");
        errors.push(`${model}: HTTP ${hfRes.status} ${txt.slice(0, 120)}`);
        continue;
      }
      const outType = hfRes.headers.get("content-type") || "image/png";
      if (!outType.startsWith("image/")) {
        errors.push(`${model}: unexpected content-type ${outType}`);
        continue;
      }
      const outBytes = await hfRes.arrayBuffer();
      return new Response(outBytes, {
        status: 200,
        headers: {
          ...corsHeaders,
          "Content-Type": outType,
          "X-BG-Model": model,
          "Cache-Control": "no-store",
        },
      });
    } catch (err) {
      errors.push(`${model}: ${err instanceof Error ? err.message : "network error"}`);
    }
  }

  return errorResponse(`Background removal failed: ${errors.join("; ")}`, 502);
});
