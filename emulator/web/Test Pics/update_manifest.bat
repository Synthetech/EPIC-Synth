@echo off
powershell -NoProfile -ExecutionPolicy Bypass -Command "$exts = @('.jpg','.jpeg','.png','.webp','.bmp','.svg','.gif'); $files = Get-ChildItem -File | Where-Object { $exts -contains $_.Extension.ToLower() } | Select-Object -ExpandProperty Name; $arr = @($files); $json = ConvertTo-Json -InputObject $arr -Compress; Set-Content -Path 'manifest.js' -Value ('window.testPicsManifest = ' + $json + ';') -Encoding UTF8"
echo Manifest updated successfully!
