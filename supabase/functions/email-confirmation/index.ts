const html = `<!doctype html>
<html lang="id">
<head>
  <meta charset="utf-8">
  <meta name="viewport" content="width=device-width, initial-scale=1">
  <meta name="theme-color" content="#171226">
  <title>Email confirmation · Image Overlay</title>
  <style>
    :root { color-scheme: dark; font-family: "Segoe UI", Arial, sans-serif; background: #100d19; color: #fff5fb; }
    * { box-sizing: border-box; }
    body {
      min-height: 100vh; margin: 0; display: grid; place-items: center; padding: 24px;
      background: radial-gradient(ellipse at 18% 8%, #762c644d, transparent 38%),
        radial-gradient(ellipse at 90% 85%, #345da544, transparent 35%), #100d19;
    }
    main {
      width: min(560px, 100%); padding: clamp(28px, 7vw, 52px); text-align: center;
      border: 1px solid #ffffff20; border-radius: 26px;
      background: linear-gradient(145deg, #251c36ee, #171421f5);
      box-shadow: 0 28px 90px #0008, 0 0 42px #e75ca51c;
      animation: arrive .55s cubic-bezier(.2,.8,.2,1) both;
    }
    .icon {
      width: 68px; height: 68px; display: grid; place-items: center; margin: 0 auto 22px;
      border: 1px solid #f18bc166; border-radius: 22px; background: #f18bc11c;
      color: #f5a1c9; font-size: 32px;
    }
    .eyebrow { margin: 0 0 9px; color: #f3a5cd; font-size: 11px; font-weight: 700; letter-spacing: .18em; text-transform: uppercase; }
    h1 { margin: 0; font-size: clamp(28px, 6vw, 40px); letter-spacing: -.03em; }
    p { margin: 16px 0 0; color: #c9c1d4; line-height: 1.7; }
    .status { min-height: 26px; margin-top: 18px; color: #f3a5cd; font-weight: 700; }
    a {
      display: inline-block; margin-top: 24px; padding: 12px 20px; border-radius: 14px;
      background: linear-gradient(110deg, #f18bc1, #b78bee); color: #211426;
      font-weight: 700; text-decoration: none; transition: transform .18s ease;
    }
    a:hover { transform: translateY(-2px); }
    small { display: block; margin-top: 22px; color: #8d849a; line-height: 1.6; }
    @keyframes arrive { from { opacity: 0; transform: translateY(12px) scale(.98); } to { opacity: 1; transform: none; } }
    @media (prefers-reduced-motion: reduce) { *, *::before, *::after { animation: none !important; transition: none !important; } }
  </style>
</head>
<body>
  <main>
    <div class="icon" id="icon" aria-hidden="true">✦</div>
    <p class="eyebrow">Geometry Dash · Community</p>
    <h1 id="title">Email confirmation</h1>
    <p id="message">Checking the confirmation result…</p>
    <div class="status" id="status" role="status" aria-live="polite"></div>
    <a href="https://github.com/mimiixann-bit/image-overlay">Image Overlay project</a>
    <small>After confirming, return to Geometry Dash and sign in from Gallery → Account.</small>
  </main>
  <script>
    const query = new URLSearchParams(location.search);
    const fragment = new URLSearchParams(location.hash.slice(1));
    const error = fragment.get("error_description") || query.get("error_description") ||
      fragment.get("error") || query.get("error");
    const confirmed = fragment.has("access_token") || fragment.has("code") || query.has("code");
    const title = document.getElementById("title");
    const message = document.getElementById("message");
    const status = document.getElementById("status");
    const icon = document.getElementById("icon");

    if (error) {
      title.textContent = "Confirmation link unavailable";
      message.textContent = "The link may have expired or already been used. Request a new confirmation email from the game.";
      status.textContent = error;
      icon.textContent = "!";
    } else if (confirmed) {
      title.textContent = "You're all set!";
      message.textContent = "Your email confirmation was successful.";
      status.textContent = "Email confirmed";
      icon.textContent = "✓";
    } else {
      title.textContent = "Check your email";
      message.textContent = "Open the confirmation link from your inbox. Once it succeeds, return to the game and sign in.";
      status.textContent = "Image Overlay account";
    }

    if (location.hash) history.replaceState(null, "", location.pathname + location.search);
  </script>
</body>
</html>`;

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
      "Cache-Control": "no-store",
      "Referrer-Policy": "no-referrer",
      "X-Content-Type-Options": "nosniff",
      "Content-Security-Policy":
        "default-src 'none'; style-src 'unsafe-inline'; script-src 'unsafe-inline'; base-uri 'none'; frame-ancestors 'none'",
    },
  });
});
