const html = `<!doctype html>
<html lang="en">
<head>
  <meta charset="utf-8" />
  <meta name="viewport" content="width=device-width, initial-scale=1" />
  <meta name="theme-color" content="#0f0c1a" />
  <title>Image Overlay · Geometry Dash Mod</title>
  <link rel="preconnect" href="https://fonts.googleapis.com" />
  <link rel="preconnect" href="https://fonts.gstatic.com" crossorigin />
  <link href="https://fonts.googleapis.com/css2?family=Space+Grotesk:wght@500;700&family=Inter:wght@400;500;600;700&display=swap" rel="stylesheet" />
  <style>
    :root {
      --bg: #0b0914;
      --surface: rgba(25, 20, 42, 0.72);
      --surface-2: rgba(38, 30, 62, 0.68);
      --border: rgba(255, 255, 255, 0.11);
      --text: #f7f4ff;
      --muted: #b8afd0;
      --pink: #f18bc1;
      --violet: #9e7bff;
      --cyan: #67d6f5;
      --green: #4ce0a2;
    }
    * { box-sizing: border-box; }
    html { scroll-behavior: smooth; }
    body {
      margin: 0;
      min-height: 100vh;
      font-family: "Inter", system-ui, -apple-system, sans-serif;
      background:
        radial-gradient(ellipse 65% 50% at 15% 10%, rgba(241, 139, 193, 0.22), transparent 60%),
        radial-gradient(ellipse 55% 45% at 88% 18%, rgba(103, 214, 245, 0.18), transparent 60%),
        radial-gradient(ellipse 60% 50% at 50% 95%, rgba(158, 123, 255, 0.18), transparent 60%),
        var(--bg);
      color: var(--text);
      overflow-x: hidden;
    }
    .grid-bg {
      position: fixed;
      inset: 0;
      background-image:
        linear-gradient(rgba(255,255,255,0.03) 1px, transparent 1px),
        linear-gradient(90deg, rgba(255,255,255,0.03) 1px, transparent 1px);
      background-size: 44px 44px;
      pointer-events: none;
      z-index: 0;
    }
    .wrap {
      position: relative;
      z-index: 1;
      max-width: 1100px;
      margin: 0 auto;
      padding: 24px 20px 80px;
    }
    nav {
      display: flex;
      align-items: center;
      justify-content: space-between;
      gap: 16px;
      padding: 12px 18px;
      border-radius: 18px;
      background: var(--surface);
      border: 1px solid var(--border);
      backdrop-filter: blur(18px);
    }
    .brand {
      display: flex;
      align-items: center;
      gap: 12px;
      font-family: "Space Grotesk", sans-serif;
      font-weight: 700;
      font-size: 1.1rem;
      letter-spacing: -0.02em;
    }
    .brand-dot {
      width: 14px;
      height: 14px;
      border-radius: 5px;
      background: linear-gradient(135deg, var(--pink), var(--violet), var(--cyan));
      box-shadow: 0 0 18px rgba(241, 139, 193, 0.7);
    }
    .nav-links {
      display: flex;
      align-items: center;
      gap: 18px;
      flex-wrap: wrap;
    }
    .nav-links a {
      color: var(--muted);
      text-decoration: none;
      font-size: 0.92rem;
      font-weight: 500;
      transition: color .2s;
    }
    .nav-links a:hover { color: var(--text); }
    .btn {
      display: inline-flex;
      align-items: center;
      justify-content: center;
      gap: 8px;
      padding: 11px 20px;
      border-radius: 13px;
      border: 1px solid transparent;
      font-weight: 600;
      font-size: 0.94rem;
      text-decoration: none;
      cursor: pointer;
      transition: transform .18s ease, box-shadow .18s ease, background .18s ease;
    }
    .btn:hover { transform: translateY(-2px); }
    .btn-primary {
      background: linear-gradient(115deg, var(--pink), var(--violet));
      color: #120b1c;
      box-shadow: 0 10px 30px rgba(158, 123, 255, 0.35);
    }
    .btn-ghost {
      background: var(--surface-2);
      border-color: var(--border);
      color: var(--text);
    }

    /* Auth / Email Confirmation Card */
    .auth-banner {
      display: none;
      margin-top: 26px;
      padding: 28px;
      border-radius: 24px;
      background: linear-gradient(145deg, rgba(39, 28, 66, 0.92), rgba(20, 16, 35, 0.95));
      border: 1px solid rgba(241, 139, 193, 0.45);
      box-shadow: 0 24px 70px rgba(0, 0, 0, 0.55), 0 0 40px rgba(241, 139, 193, 0.16);
      animation: popIn .45s cubic-bezier(.2, .9, .2, 1) both;
    }
    .auth-banner.visible { display: block; }
    .auth-head {
      display: flex;
      align-items: center;
      gap: 16px;
      flex-wrap: wrap;
    }
    .auth-badge {
      width: 54px;
      height: 54px;
      border-radius: 16px;
      display: grid;
      place-items: center;
      font-size: 26px;
      background: rgba(76, 224, 162, 0.15);
      border: 1px solid rgba(76, 224, 162, 0.45);
      color: var(--green);
    }
    .auth-badge.error {
      background: rgba(255, 102, 130, 0.15);
      border-color: rgba(255, 102, 130, 0.45);
      color: #ff8299;
    }
    .token-box {
      margin-top: 18px;
      display: none;
      gap: 10px;
      align-items: center;
      flex-wrap: wrap;
    }
    .token-box.visible { display: flex; }
    .token-input {
      flex: 1;
      min-width: 220px;
      padding: 11px 14px;
      border-radius: 12px;
      border: 1px solid var(--border);
      background: rgba(10, 8, 18, 0.8);
      color: var(--cyan);
      font-family: ui-monospace, SFMono-Regular, Consolas, monospace;
      font-size: 0.85rem;
    }

    /* Hero */
    .hero {
      display: grid;
      grid-template-columns: 1.15fr 0.85fr;
      gap: 34px;
      align-items: center;
      margin-top: 48px;
    }
    @media (max-width: 860px) {
      .hero { grid-template-columns: 1fr; }
    }
    .pill {
      display: inline-flex;
      align-items: center;
      gap: 8px;
      padding: 6px 13px;
      border-radius: 999px;
      background: rgba(241, 139, 193, 0.14);
      border: 1px solid rgba(241, 139, 193, 0.35);
      color: var(--pink);
      font-size: 0.8rem;
      font-weight: 700;
      letter-spacing: 0.06em;
      text-transform: uppercase;
    }
    h1 {
      font-family: "Space Grotesk", sans-serif;
      font-size: clamp(2.2rem, 5vw, 3.6rem);
      line-height: 1.06;
      letter-spacing: -0.03em;
      margin: 16px 0 14px;
    }
    .gradient-text {
      background: linear-gradient(110deg, #fff, var(--pink) 45%, var(--cyan));
      -webkit-background-clip: text;
      -webkit-text-fill-color: transparent;
    }
    .lead {
      color: var(--muted);
      font-size: 1.06rem;
      line-height: 1.7;
      margin: 0 0 26px;
    }
    .hero-actions {
      display: flex;
      gap: 12px;
      flex-wrap: wrap;
    }

    /* Interactive Mosaic Preview */
    .preview-card {
      padding: 18px;
      border-radius: 24px;
      background: var(--surface);
      border: 1px solid var(--border);
      backdrop-filter: blur(18px);
      box-shadow: 0 25px 70px rgba(0,0,0,0.45);
    }
    .gd-stage {
      position: relative;
      height: 270px;
      border-radius: 16px;
      overflow: hidden;
      background: #14366e;
      border: 1px solid rgba(255,255,255,0.14);
    }
    .mosaic {
      position: absolute;
      inset: 0;
      display: grid;
      grid-template-columns: repeat(6, 1fr);
      grid-template-rows: repeat(4, 1fr);
      gap: 3px;
      padding: 3px;
      opacity: 0.85;
      transition: filter .25s ease;
    }
    .tile {
      border-radius: 6px;
      background: linear-gradient(135deg, rgba(241,139,193,0.45), rgba(103,214,245,0.35));
      border: 1px solid rgba(255,255,255,0.16);
      display: grid;
      place-items: center;
      font-size: 1.35rem;
      transition: transform .25s ease;
    }
    .tile:hover { transform: scale(0.96); }
    .tile.big { grid-column: span 2; grid-row: span 2; }
    .tile.wide { grid-column: span 2; }
    .tile.tall { grid-row: span 2; }
    .gd-ground {
      position: absolute;
      left: 0; right: 0; bottom: 0;
      height: 46px;
      background: linear-gradient(180deg, #1b56b5, #0f3270);
      border-top: 2px solid #9bd0ff;
      display: flex;
      align-items: center;
      padding-left: 56px;
    }
    .gd-cube {
      position: relative;
      top: -34px;
      width: 32px;
      height: 32px;
      border-radius: 5px;
      background: #a5ff2b;
      border: 2px solid #132104;
      box-shadow: 0 0 18px rgba(165, 255, 43, 0.45);
      display: grid;
      place-items: center;
    }
    .gd-cube::after {
      content: "";
      width: 12px;
      height: 12px;
      background: #2bd8ff;
      border: 2px solid #132104;
    }
    .stage-controls {
      margin-top: 14px;
      display: flex;
      align-items: center;
      justify-content: space-between;
      gap: 10px;
      flex-wrap: wrap;
      font-size: 0.85rem;
      color: var(--muted);
    }
    .tint-dots { display: flex; gap: 8px; }
    .tint-dot {
      width: 20px; height: 20px; border-radius: 50%; border: 2px solid rgba(255,255,255,0.4); cursor: pointer;
    }

    /* Features */
    .section-title {
      font-family: "Space Grotesk", sans-serif;
      font-size: 1.75rem;
      margin: 68px 0 22px;
      letter-spacing: -0.02em;
    }
    .features {
      display: grid;
      grid-template-columns: repeat(auto-fit, minmax(240px, 1fr));
      gap: 16px;
    }
    .card {
      padding: 22px;
      border-radius: 20px;
      background: var(--surface);
      border: 1px solid var(--border);
      transition: transform .2s ease, border-color .2s ease;
    }
    .card:hover {
      transform: translateY(-3px);
      border-color: rgba(241, 139, 193, 0.4);
    }
    .card-icon {
      font-size: 1.5rem;
      margin-bottom: 10px;
    }
    .card h3 {
      margin: 0 0 8px;
      font-size: 1.05rem;
    }
    .card p {
      margin: 0;
      color: var(--muted);
      font-size: 0.92rem;
      line-height: 1.6;
    }
    footer {
      margin-top: 72px;
      padding-top: 24px;
      border-top: 1px solid var(--border);
      display: flex;
      justify-content: space-between;
      flex-wrap: wrap;
      gap: 12px;
      color: var(--muted);
      font-size: 0.88rem;
    }
    @keyframes popIn {
      from { opacity: 0; transform: translateY(12px) scale(0.98); }
      to { opacity: 1; transform: none; }
    }
  </style>
</head>
<body>
  <div class="grid-bg"></div>
  <div class="wrap">
    <nav>
      <div class="brand">
        <span class="brand-dot"></span>
        <span>Image Overlay</span>
      </div>
      <div class="nav-links">
        <a href="#features">Features</a>
        <a href="https://github.com/mimiixann-bit/image-overlay" target="_blank" rel="noreferrer">GitHub</a>
        <a href="https://github.com/mimiixann-bit/image-overlay/releases" class="btn btn-primary" style="padding: 8px 15px; font-size: 0.86rem;">Download Mod</a>
      </div>
    </nav>

    <!-- Dynamic Auth / Email Confirmation / Discord OAuth Landing -->
    <section id="authBanner" class="auth-banner" aria-live="polite">
      <div class="auth-head">
        <div id="authBadge" class="auth-badge">✓</div>
        <div>
          <h2 id="authTitle" style="margin: 0 0 6px;">Email Confirmed!</h2>
          <p id="authMessage" style="margin: 0; color: var(--muted); line-height: 1.6;">
            Your Image Overlay account is verified. Return to Geometry Dash and sign in!
          </p>
        </div>
      </div>
      <div id="tokenBox" class="token-box">
        <input id="tokenInput" class="token-input" type="text" readonly value="" />
        <button id="copyTokenBtn" class="btn btn-primary" type="button">Copy Login Token</button>
      </div>
    </section>

    <section class="hero">
      <div>
        <span class="pill">Geode Mod · v1.4+</span>
        <h1>Transform Geometry Dash with <span class="gradient-text">Layers, AI &amp; Backdrops</span></h1>
        <p class="lead">
          Pin images, animated GIFs, and looping videos anywhere over Geometry Dash.
          Remove backgrounds automatically, craft GD-style mosaic backdrops, browse the community gallery,
          and generate art with built-in free AI agents.
        </p>
        <div class="hero-actions">
          <a href="https://github.com/mimiixann-bit/image-overlay/releases" class="btn btn-primary">Get Image Overlay</a>
          <a href="#features" class="btn btn-ghost">Explore Features</a>
        </div>
      </div>

      <div class="preview-card">
        <div class="gd-stage" id="gdStage">
          <div class="mosaic" id="mosaic">
            <div class="tile big">🌸</div>
            <div class="tile">✨</div>
            <div class="tile tall">🎨</div>
            <div class="tile big">🦊</div>
            <div class="tile">⚡</div>
            <div class="tile wide">🎮</div>
            <div class="tile">💫</div>
            <div class="tile">🌙</div>
          </div>
          <div class="gd-ground" id="gdGround">
            <div class="gd-cube"></div>
          </div>
        </div>
        <div class="stage-controls">
          <span>Interactive Backdrop Tint</span>
          <div class="tint-dots">
            <button class="tint-dot" style="background:#14366e" data-bg="#14366e" data-g1="#1b56b5" data-g2="#0f3270" aria-label="Blue"></button>
            <button class="tint-dot" style="background:#5a1954" data-bg="#5a1954" data-g1="#8b2a82" data-g2="#3b0d37" aria-label="Pink"></button>
            <button class="tint-dot" style="background:#154b45" data-bg="#154b45" data-g1="#1d786e" data-g2="#0c2d29" aria-label="Teal"></button>
            <button class="tint-dot" style="background:#461e1b" data-bg="#461e1b" data-g1="#7a322c" data-g2="#2d110f" aria-label="Crimson"></button>
          </div>
        </div>
      </div>
    </section>

    <h2 id="features" class="section-title">Everything Inside the Mod</h2>
    <section class="features">
      <article class="card">
        <div class="card-icon">🖼️</div>
        <h3>Multi-Layer Overlays</h3>
        <p>Stack images, GIFs, and videos with per-layer opacity, rotation, crop, ratio swap, and live drag-and-pinch edit mode.</p>
      </article>
      <article class="card">
        <div class="card-icon">🧱</div>
        <h3>GD Mosaic Backdrops</h3>
        <p>Inject custom artwork directly behind your menus and levels in an authentic Geometry Dash tiled block layout that tints with the level.</p>
      </article>
      <article class="card">
        <div class="card-icon">🤖</div>
        <h3>Free AI Studio</h3>
        <p>Chat with free AI agents or generate custom images, animated GIFs, and looping videos right inside the popup.</p>
      </article>
      <article class="card">
        <div class="card-icon">🌐</div>
        <h3>Community Gallery</h3>
        <p>Sign in with Email or Discord to browse, filter, preview, and share overlays and backdrops with other players.</p>
      </article>
    </section>

    <footer>
      <span>Image Overlay by <strong>mimiixann</strong></span>
      <span>Built for Geometry Dash &amp; Geode</span>
    </footer>
  </div>

  <script>
    (function () {
      const query = new URLSearchParams(location.search);
      const hashStr = location.hash.startsWith("#") ? location.hash.slice(1) : "";
      const fragment = new URLSearchParams(hashStr);

      const error = fragment.get("error_description") || query.get("error_description") ||
                    fragment.get("error") || query.get("error");
      const accessToken = fragment.get("access_token") || query.get("access_token");
      const type = fragment.get("type") || query.get("type");
      const isConfirm = hashStr === "confirm" || type === "signup" || type === "email" || query.has("code");
      const isOAuth = hashStr.includes("auth-callback") || (Boolean(accessToken) && !isConfirm);

      const banner = document.getElementById("authBanner");
      const badge = document.getElementById("authBadge");
      const title = document.getElementById("authTitle");
      const msg = document.getElementById("authMessage");
      const tokenBox = document.getElementById("tokenBox");
      const tokenInput = document.getElementById("tokenInput");
      const copyBtn = document.getElementById("copyTokenBtn");

      if (error) {
        banner.classList.add("visible");
        badge.classList.add("error");
        badge.textContent = "!";
        title.textContent = "Verification Unavailable";
        msg.textContent = error;
      } else if (accessToken && (isOAuth || fragment.get("provider_token"))) {
        banner.classList.add("visible");
        badge.textContent = "✓";
        title.textContent = "Discord Login Ready!";
        msg.textContent = "Copy your login token below, then paste it into Geometry Dash → Gallery → Account → Verify.";
        tokenInput.value = accessToken;
        tokenBox.classList.add("visible");
      } else if (isConfirm || accessToken) {
        banner.classList.add("visible");
        badge.textContent = "✓";
        title.textContent = "Email Confirmed!";
        msg.textContent = "Your email address is verified. Return to Geometry Dash and sign in from Gallery → Account.";
      }

      if (copyBtn) {
        copyBtn.addEventListener("click", async () => {
          try {
            await navigator.clipboard.writeText(tokenInput.value);
            copyBtn.textContent = "Copied!";
            setTimeout(() => (copyBtn.textContent = "Copy Login Token"), 2000);
          } catch {
            tokenInput.select();
            document.execCommand("copy");
            copyBtn.textContent = "Copied!";
          }
        });
      }

      if (location.hash && (accessToken || error)) {
        history.replaceState(null, "", location.pathname + location.search);
      }

      // Interactive GD stage tint switcher
      const stage = document.getElementById("gdStage");
      const ground = document.getElementById("gdGround");
      document.querySelectorAll(".tint-dot").forEach((dot) => {
        dot.addEventListener("click", () => {
          stage.style.background = dot.dataset.bg;
          ground.style.background = \`linear-gradient(180deg, \${dot.dataset.g1}, \${dot.dataset.g2})\`;
        });
      });
    })();
  </script>
</body>
</html>
`;

Deno.serve((request: Request) => {
  if (request.method !== "GET") {
    return new Response("Method not allowed.", {
      status: 405,
      headers: { Allow: "GET", "Cache-Control": "no-store" },
    });
  }

  return new Response(html, {
    headers: {
      "Content-Type": "text/html; charset=utf-8",
      "Cache-Control": "public, max-age=300",
      "Referrer-Policy": "no-referrer",
      "X-Content-Type-Options": "nosniff",
      "Content-Security-Policy":
        "default-src 'none'; style-src 'unsafe-inline' https://fonts.googleapis.com; font-src https://fonts.gstatic.com; script-src 'unsafe-inline'; base-uri 'none'; frame-ancestors 'none'",
    },
  });
});