$port = 8085
$prefix = "http://localhost:$port/"
$listener = New-Object System.Net.HttpListener
$listener.Prefixes.Add($prefix)

try {
    $listener.Start()
} catch {
    Write-Host "[ERROR] Could not start server on port $port. Is another server already running?" -ForegroundColor Red
    pause
    exit
}

Write-Host "==========================================================" -ForegroundColor Cyan
Write-Host "  Beepy Synth Pro Web Server running on $prefix" -ForegroundColor Green
Write-Host "  (Native Windows Server - No Node or Python required!)" -ForegroundColor Yellow
Write-Host "  Keep this window open while using the synth." -ForegroundColor Gray
Write-Host "==========================================================" -ForegroundColor Cyan

$mime = @{
    ".html" = "text/html; charset=utf-8"
    ".js"   = "application/javascript; charset=utf-8"
    ".css"  = "text/css; charset=utf-8"
    ".wasm" = "application/wasm"
    ".jpg"  = "image/jpeg"
    ".jpeg" = "image/jpeg"
    ".png"  = "image/png"
    ".svg"  = "image/svg+xml"
    ".ico"  = "image/x-icon"
}

$baseDir = $PSScriptRoot
if (-not $baseDir) { $baseDir = Get-Location }

try {
    while ($listener.IsListening) {
        $context = $listener.GetContext()
        $request = $context.Request
        $response = $context.Response

        if ($request.HttpMethod -eq "POST" -and $request.Url.LocalPath -eq "/api/save_default_bundle") {
            try {
                $reader = New-Object System.IO.StreamReader($request.InputStream, $request.ContentEncoding)
                $body = $reader.ReadToEnd()
                $json = $body | ConvertFrom-Json
                if ($json.presets) {
                    $presetsJson = ConvertTo-Json -InputObject $json.presets -Depth 10
                    $content = "// Automatically bundled default User Presets`nwindow.DEFAULT_USER_PRESETS = $presetsJson;`n"
                    [System.IO.File]::WriteAllText((Join-Path $baseDir "js\default_user_presets.js"), $content)
                }
                if ($json.eepromB64) {
                    $eepromContent = "// Automatically bundled default 64KB Virtual EEPROM`nwindow.DEFAULT_EEPROM_B64 = `"$($json.eepromB64)`";`n"
                    [System.IO.File]::WriteAllText((Join-Path $baseDir "js\default_eeprom_data.js"), $eepromContent)
                }
                $resBytes = [System.Text.Encoding]::UTF8.GetBytes('{"success":true}')
                $response.ContentType = "application/json"
                $response.ContentLength64 = $resBytes.Length
                $response.OutputStream.Write($resBytes, 0, $resBytes.Length)
            } catch {
                $errBytes = [System.Text.Encoding]::UTF8.GetBytes('{"error":"' + $_.Exception.Message + '"}')
                $response.StatusCode = 500
                $response.ContentType = "application/json"
                $response.ContentLength64 = $errBytes.Length
                $response.OutputStream.Write($errBytes, 0, $errBytes.Length)
            }
            $response.OutputStream.Close()
            continue
        }

        $localPath = $request.Url.LocalPath.TrimStart('/')
        if ($localPath -eq "" -or $localPath -eq "/") { $localPath = "index.html" }
        $localPath = [System.Uri]::UnescapeDataString($localPath)
        $filePath = Join-Path $baseDir $localPath

        if (Test-Path $filePath -PathType Leaf) {
            $ext = [System.IO.Path]::GetExtension($filePath).ToLower()
            $contentType = "application/octet-stream"
            if ($mime.ContainsKey($ext)) { $contentType = $mime[$ext] }
            
            $response.ContentType = $contentType
            $response.Headers.Add("Cache-Control", "no-cache, no-store, must-revalidate")
            
            $bytes = [System.IO.File]::ReadAllBytes($filePath)
            $response.ContentLength64 = $bytes.Length
            $response.OutputStream.Write($bytes, 0, $bytes.Length)
        } else {
            $response.StatusCode = 404
            $errBytes = [System.Text.Encoding]::UTF8.GetBytes("File Not Found")
            $response.ContentLength64 = $errBytes.Length
            $response.OutputStream.Write($errBytes, 0, $errBytes.Length)
        }
        $response.OutputStream.Close()
    }
} finally {
    $listener.Stop()
}
