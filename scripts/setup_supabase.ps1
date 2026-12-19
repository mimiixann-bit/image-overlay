param(
    [Parameter(Mandatory = $true)]
    [string]$KeysJson,
    [Parameter(Mandatory = $true)]
    [string]$ProjectRef,
    [string]$OpenRouterKey = "",
    [string]$FreeLlmApiUrl = "",
    [string]$FreeLlmApiKey = "",
    [string]$FreeLlmModel = ""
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
        $platforms[$entry.platform.ToString().ToLowerInvariant()] = $entry.key.ToString()
    }
}

if ($platforms.ContainsKey("google")) { $secretArgs += "GOOGLE_API_KEY=$($platforms['google'])" }
if ($platforms.ContainsKey("groq")) { $secretArgs += "GROQ_API_KEY=$($platforms['groq'])" }
if ($platforms.ContainsKey("mistral")) { $secretArgs += "MISTRAL_API_KEY=$($platforms['mistral'])" }
if ($OpenRouterKey) { $secretArgs += "OPENROUTER_API_KEY=$OpenRouterKey" }
if ($FreeLlmApiUrl) { $secretArgs += "FREE_LLM_API_URL=$FreeLlmApiUrl" }
if ($FreeLlmApiKey) { $secretArgs += "FREE_LLM_API_KEY=$FreeLlmApiKey" }
if ($FreeLlmModel) { $secretArgs += "FREE_LLM_MODEL=$FreeLlmModel" }

& supabase login
& supabase link --project-ref $ProjectRef
& supabase db push
if ($secretArgs.Count -gt 0) {
    & supabase secrets set @secretArgs
}
& supabase functions deploy ai-chat
& supabase functions deploy ai-tags
& supabase functions deploy community-image

Write-Host "Done. API secret values were sent only to Supabase secrets and were not written to repository files." -ForegroundColor Green
