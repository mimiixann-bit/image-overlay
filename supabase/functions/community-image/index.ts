import {
  corsHeaders,
  errorResponse,
  getAuthenticatedUser,
} from "../_shared/http.ts";

function encodeObjectPath(path: string): string {
  return path.split("/").map(encodeURIComponent).join("/");
}

Deno.serve(async (request: Request) => {
  if (request.method === "OPTIONS") {
    return new Response("ok", { headers: corsHeaders });
  }
  if (request.method !== "GET") return errorResponse("Method not allowed", 405);

  try {
    const id = new URL(request.url).searchParams.get("id");
    if (!id || !/^[0-9a-f]{8}-[0-9a-f]{4}-[1-8][0-9a-f]{3}-[89ab][0-9a-f]{3}-[0-9a-f]{12}$/i.test(id)) {
      return errorResponse("A valid image id is required.", 400);
    }

    const supabaseUrl = Deno.env.get("SUPABASE_URL");
    const serviceKey = Deno.env.get("SUPABASE_SERVICE_ROLE_KEY");
    if (!supabaseUrl || !serviceKey) {
      return errorResponse("Community image access is not configured.", 503);
    }

    const metadataUrl = new URL(`${supabaseUrl}/rest/v1/community_images`);
    metadataUrl.searchParams.set("id", `eq.${id}`);
    metadataUrl.searchParams.set("select", "object_path,is_nsfw,is_published");
    metadataUrl.searchParams.set("limit", "1");
    const metadataResponse = await fetch(metadataUrl, {
      headers: {
        Authorization: `Bearer ${serviceKey}`,
        apikey: serviceKey,
      },
    });
    if (!metadataResponse.ok) {
      return errorResponse("Could not load community image metadata.", 502);
    }

    const rows = await metadataResponse.json();
    const image = Array.isArray(rows) ? rows[0] : null;
    if (!image || !image.is_published) return errorResponse("Image not found.", 404);
    if (image.is_nsfw && !await getAuthenticatedUser(request)) {
      return errorResponse("Sign in is required to view this image.", 401);
    }
    if (typeof image.object_path !== "string") {
      return errorResponse("Community image metadata is invalid.", 502);
    }

    const imageResponse = await fetch(
      `${supabaseUrl}/storage/v1/object/community-images/${encodeObjectPath(image.object_path)}`,
      {
        headers: {
          Authorization: `Bearer ${serviceKey}`,
          apikey: serviceKey,
        },
      },
    );
    if (!imageResponse.ok || !imageResponse.body) {
      return errorResponse("Could not access the community image.", 502);
    }

    const contentType = imageResponse.headers.get("Content-Type");
    if (!["image/jpeg", "image/png", "image/webp", "image/gif"].includes(contentType ?? "")) {
      return errorResponse("Community image has an unsupported file type.", 415);
    }

    return new Response(imageResponse.body, {
      headers: {
        ...corsHeaders,
        "Content-Type": contentType,
        "Cache-Control": "private, no-store",
        Vary: "Authorization",
      },
    });
  } catch {
    return errorResponse("Unable to retrieve the community image.", 502);
  }
});
