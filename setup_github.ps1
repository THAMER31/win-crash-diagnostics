# setup_github.ps1
# Run this script once from inside the win-crash-diagnostics folder.
# Requires: Git + GitHub CLI (gh) installed and authenticated.
#
# Usage:
#   cd win-crash-diagnostics
#   .\setup_github.ps1

$ErrorActionPreference = "Stop"
$repoName = "win-crash-diagnostics"
$description = "Production-grade Windows crash diagnostics: SEH, minidumps, and ETW-based fault correlation."

Write-Host "`n==> Creating GitHub repository..." -ForegroundColor Cyan
gh repo create $repoName `
    --public `
    --description $description `
    --source . `
    --remote origin `
    --push

Write-Host "`n==> Done! View your repo at:" -ForegroundColor Green
Write-Host "    https://github.com/THAMER31/$repoName" -ForegroundColor Yellow
