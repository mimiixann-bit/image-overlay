param(
    [Parameter(Mandatory = $true)]
    [string]$KeysJson,
    [Parameter(Mandatory = $true)]
    [string]$ProjectRef,
    [string]$FreeLlmApiUrl = "",
    [string]$FreeLlmModel = "",
    [switch]$ConfirmHostedChanges
)

$ErrorActionPreference = "Stop"
$jsonPath = (Resolve-Path $KeysJson).Path
$data = Get-Content -Raw -Path $jsonPath | ConvertFrom-Json
$supabase = Get-Command supabase -ErrorAction SilentlyContinue
if (-not $supabase) {
    throw "Supabase CLI is not installed or is not on PATH."
}

$secretArgs = @()
$platforms = @{}
foreach ($entry in $data.keys) {
    if ($entry.platform -and $entry.key) {
        $platform = $entry.platform.ToString().ToLowerInvariant() -replace '[^a-z0-9]', ''
        $platforms[$platform] = $entry.key.ToString()
    }
}

if ($platforms.ContainsKey("google")) { $secretArgs += "GOOGLE_API_KEY=$($platforms['google'])" }
if ($platforms.ContainsKey("groq")) { $secretArgs += "GROQ_API_KEY=$($platforms['groq'])" }
if ($platforms.ContainsKey("mistral")) { $secretArgs += "MISTRAL_API_KEY=$($platforms['mistral'])" }
if ($platforms.ContainsKey("openrouter")) { $secretArgs += "OPENROUTER_API_KEY=$($platforms['openrouter'])" }
if ($platforms.ContainsKey("freellmapi")) { $secretArgs += "FREE_LLM_API_KEY=$($platforms['freellmapi'])" }
if ($FreeLlmApiUrl) { $secretArgs += "FREE_LLM_API_URL=$FreeLlmApiUrl" }
if ($FreeLlmModel) { $secretArgs += "FREE_LLM_MODEL=$FreeLlmModel" }

& supabase link --project-ref $ProjectRef
if ($LASTEXITCODE -ne 0) { throw "Could not link the Supabase project." }
$hostedArgs = @()
if ($ConfirmHostedChanges) { $hostedArgs += "--yes" }
& supabase db push --remote @hostedArgs
if ($LASTEXITCODE -ne 0) { throw "Supabase database migration failed." }
if ($secretArgs.Count -gt 0) {
    $secretFile = Join-Path ([System.IO.Path]::GetTempPath()) ("image-overlay-secrets-" + [guid]::NewGuid().ToString("N") + ".env")
    try {
        foreach ($secret in $secretArgs) {
            if ($secret -match "[`r`n]") { throw "A secret contained an unsupported newline." }
        }
        [System.IO.File]::WriteAllLines($secretFile, $secretArgs, [System.Text.UTF8Encoding]::new($false))
        & supabase secrets set --remote=$ProjectRef --env-file $secretFile @hostedArgs
        if ($LASTEXITCODE -ne 0) { throw "Supabase secret setup failed. Secret values were not logged." }
    }
    finally {
        if (Test-Path -LiteralPath $secretFile) {
            Remove-Item -LiteralPath $secretFile -Force
        }
    }
}
& supabase functions deploy ai-chat --remote=$ProjectRef @hostedArgs
if ($LASTEXITCODE -ne 0) { throw "Could not deploy the AI chat function." }
& supabase functions deploy ai-tags --remote=$ProjectRef @hostedArgs
if ($LASTEXITCODE -ne 0) { throw "Could not deploy the AI tag function." }
& supabase functions deploy community-image --remote=$ProjectRef @hostedArgs
if ($LASTEXITCODE -ne 0) { throw "Could not deploy the community image function." }

Write-Host "Done. API secret values were sent only to Supabase secrets and were not written to repository files." -ForegroundColor Green
