param(
    [string]$Root = "D:\k11c_firmware\day23_ota",
    [int]$Port = 8088
)
$listener = New-Object System.Net.HttpListener
$listener.Prefixes.Add("http://+:$Port/")
$listener.Start()
Write-Host "K11C OTA Release Server listening on http://0.0.0.0:$Port/ (Root: $Root)"
Write-Host "Press Ctrl+C to stop."

try {
    while ($listener.IsListening) {
        $task = $listener.GetContextAsync()
        while (-not $task.AsyncWaitHandle.WaitOne(200)) { }
        $ctx = $task.GetAwaiter().GetResult()
        $res = $ctx.Response
        try {
            $relPath = [System.Uri]::UnescapeDataString($ctx.Request.Url.AbsolutePath.TrimStart('/'))
            if ([string]::IsNullOrEmpty($relPath)) { $relPath = "ota_manifest.json" }
            $fullPath = Join-Path $Root ($relPath -replace '/', '\')

            if (Test-Path $fullPath -PathType Leaf) {
                $fs = [System.IO.File]::OpenRead($fullPath)
                try {
                    $res.StatusCode = 200
                    if ($fullPath.EndsWith(".json")) {
                        $res.ContentType = "application/json; charset=utf-8"
                    } else {
                        $res.ContentType = "application/octet-stream"
                    }
                    $res.ContentLength64 = $fs.Length
                    Write-Host ("[{0}] START /{1} ({2:N2} MB)" -f (Get-Date -Format "HH:mm:ss"), $relPath, ($fs.Length / 1MB))
                    $fs.CopyTo($res.OutputStream)
                    Write-Host ("[{0}] DONE  200 /{1}" -f (Get-Date -Format "HH:mm:ss"), $relPath)
                } finally {
                    $fs.Close()
                }
            } else {
                $res.StatusCode = 404
                $buf = [System.Text.Encoding]::UTF8.GetBytes("404 Not Found")
                $res.OutputStream.Write($buf, 0, $buf.Length)
                Write-Host ("[{0}] 404 /{1}" -f (Get-Date -Format "HH:mm:ss"), $relPath)
            }
        } catch {
            Write-Host ("[{0}] WARN: {1}" -f (Get-Date -Format "HH:mm:ss"), $_.Exception.Message)
        } finally {
            try { $res.Close() } catch { }
        }
    }
} finally {
    $listener.Stop()
}
