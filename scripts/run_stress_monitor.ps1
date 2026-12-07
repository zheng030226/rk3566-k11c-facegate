$ErrorActionPreference = "Continue"
$outDir     = "D:\k11c_firmware\day27_stress_test"
$csvPath    = Join-Path $outDir "stress_metrics.csv"
$logPath    = Join-Path $outDir "stress_logcat.txt"
$dmesgPath  = Join-Path $outDir "stress_dmesg.txt"
$reportPath = Join-Path $outDir "stress_report.txt"
$tempNode   = "/sys/class/thermal/thermal_zone0/temp"

Write-Host "=== K11C Day 27 全链路稳定性压测监控启动 ===" -ForegroundColor Cyan

adb shell "su 0 svc power stayon true" | Out-Null
$buildId   = (adb shell "su 0 getprop ro.build.id").Trim()
$enforce   = (adb shell "su 0 getenforce").Trim()
$zone0Type = ((adb shell "su 0 cat /sys/class/thermal/thermal_zone0/type") -join " ").Trim()
$dbBefore  = (adb shell "su 0 sha256sum /data/data/com.k11c.facegate/files/k11c_face_db.json").Trim()
$pirBefore = (adb shell "su 0 grep -iE 'pir|k11c' /proc/interrupts") -join "; "

adb logcat -c
$logProc = Start-Process -FilePath "adb" -ArgumentList "logcat", "-v", "time" `
    -RedirectStandardOutput $logPath -NoNewWindow -PassThru

"Timestamp,ElapsedSec,Zone0_C,CPU_MHz,PID,FD_Count,PSS_MB,Dalvik_MB,Native_MB,Swap_KB,ADB_OK" |
    Set-Content -Path $csvPath -Encoding UTF8

Write-Host "Build: $buildId | SELinux: $enforce | Zone0: $zone0Type" -ForegroundColor Green
Write-Host "现在请按剧本执行 20 轮压测；全部完成后在当前窗口按 [Q] 键结束并生成审计报告。`n" -ForegroundColor Yellow
Write-Host ("{0,-10} {1,6} {2,7} {3,8} {4,6} {5,8} {6,8} {7,8} {8,7}" -f "Time","Sec","Z0(C)","CPU(MHz)","FDs","PSS(MB)","Nat(MB)","SwapKB","ADB")
Write-Host ("-" * 82)

$startTime = Get-Date
$samples = @()
$stop = $false

try {
    while (-not $stop) {
        $now = Get-Date
        $elapsed = [int]($now - $startTime).TotalSeconds
        $ts = $now.ToString("HH:mm:ss")

        $devLine = adb devices | Select-String "\s+device$"
        if (-not $devLine) {
            Write-Host ("{0,-10} {1,6} {2,7} {3,8} {4,6} {5,8} {6,8} {7,8} {8,7}" -f $ts,$elapsed,"-","-","-","-","-","-","LOST") -ForegroundColor Red
            adb start-server | Out-Null
            for ($i = 0; $i -lt 50; $i++) {
                if ([Console]::KeyAvailable -and ([Console]::ReadKey($true).Key -eq 'Q')) { $stop = $true; break }
                Start-Sleep -Milliseconds 200
            }
            continue
        }

        $raw = adb shell "su 0 cat $tempNode /sys/devices/system/cpu/cpu0/cpufreq/scaling_cur_freq"
        $appPid = ((adb shell "pidof com.k11c.facegate") -join " ").Trim()
        if ($appPid -match "(\d+)") { $appPid = $Matches[1] } else { $appPid = "" }

        $tempC = -1.0
        $cpuM = -1
        if ($raw.Count -ge 1 -and $raw[0].Trim() -match "^\d+$") {
            $val = [double]$raw[0].Trim()
            $tempC = if ($val -gt 1000) { [math]::Round($val / 1000.0, 1) } else { [math]::Round($val, 1) }
        }
        if ($raw.Count -ge 2 -and $raw[1].Trim() -match "^\d+$") {
            $cpuM = [math]::Round([double]$raw[1].Trim() / 1000.0, 0)
        }

        $fdCnt = 0; $pssMB = 0.0; $dalMB = 0.0; $natMB = 0.0; $swapKB = 0
        if ($appPid -ne "") {
            $fdLines = @(adb shell "su 0 ls /proc/$appPid/fd")
            $fdCnt = $fdLines.Count

            $memText = (adb shell "su 0 dumpsys meminfo $appPid" | Select-String -Pattern "Native Heap|Dalvik Heap|TOTAL PSS") -join "`n"
            if ($memText -match "TOTAL PSS:\s+(\d+)")       { $pssMB  = [math]::Round([double]$Matches[1] / 1024.0, 1) }
            if ($memText -match "Dalvik Heap\s+(\d+)")      { $dalMB  = [math]::Round([double]$Matches[1] / 1024.0, 1) }
            if ($memText -match "Native Heap\s+(\d+)")      { $natMB  = [math]::Round([double]$Matches[1] / 1024.0, 1) }
            if ($memText -match "TOTAL SWAP[^:]*:\s+(\d+)") { $swapKB = [int]$Matches[1] }
        }

        $line = "$ts,$elapsed,$tempC,$cpuM,$appPid,$fdCnt,$pssMB,$dalMB,$natMB,$swapKB,1"
        Add-Content -Path $csvPath -Value $line -Encoding UTF8

        $samples += [PSCustomObject]@{
            Temp=$tempC; CPU=$cpuM; FD=$fdCnt; PSS=$pssMB; Swap=$swapKB
        }

        Write-Host ("{0,-10} {1,6} {2,7} {3,8} {4,6} {5,8} {6,8} {7,8} {8,7}" -f $ts,$elapsed,$tempC,$cpuM,$fdCnt,$pssMB,$natMB,$swapKB,"OK")

        for ($i = 0; $i -lt 75; $i++) {
            if ([Console]::KeyAvailable) {
                if ([Console]::ReadKey($true).Key -eq 'Q') { $stop = $true; break }
            }
            Start-Sleep -Milliseconds 200
        }
    }
}
finally {
    Write-Host "`n正在停止日志录制并生成全链路审计报告..." -ForegroundColor Cyan
    if ($logProc -and -not $logProc.HasExited) {
        Stop-Process -Id $logProc.Id -Force -ErrorAction SilentlyContinue
    }
    Start-Sleep -Seconds 1

    adb shell "su 0 dmesg" | Set-Content -Path $dmesgPath -Encoding UTF8
    $dbAfter  = (adb shell "su 0 sha256sum /data/data/com.k11c.facegate/files/k11c_face_db.json").Trim()
    $pirAfter = (adb shell "su 0 grep -iE 'pir|k11c' /proc/interrupts") -join "; "

    $avcDmesg  = @(Select-String -Path $dmesgPath -Pattern "avc:\s*denied")
    $avcLogcat = @(Select-String -Path $logPath   -Pattern "avc:\s*denied")
    $oopsHits  = @(Select-String -Path $dmesgPath -Pattern "Unable to handle kernel|Internal error: Oops|Call Trace|BUG:|rcu_sched self-detected")
    $fatalHits = @(Select-String -Path $logPath   -Pattern "FATAL EXCEPTION|ANR in com\.k11c\.facegate|Build fingerprint:.*crash")
    $gateHits  = @(Select-String -Path $logPath   -Pattern "K11C_GATE.*(OPEN|GRANTED|ALLOW|触发开闸|开闸|Match)" -CaseSensitive:$false)
    $servoActs = @(Select-String -Path $logPath   -Pattern "K11C_SERVO_JNI.*(90|DISABLE|openGate|GATE)")

    $validSamples = $samples | Where-Object { $_.PSS -gt 0 }
    $maxTemp = ($samples | Where-Object { $_.Temp -gt 0 } | Measure-Object -Property Temp -Maximum).Maximum
    $minCPU  = ($samples | Where-Object { $_.CPU -gt 0 }  | Measure-Object -Property CPU -Minimum).Minimum
    $pssInit = if ($validSamples.Count -gt 0) { $validSamples[0].PSS } else { 0 }
    $pssEnd  = if ($validSamples.Count -gt 0) { $validSamples[-1].PSS } else { 0 }
    $pssMax  = if ($validSamples.Count -gt 0) { ($validSamples | Measure-Object -Property PSS -Maximum).Maximum } else { 0 }
    $fdInit  = if ($validSamples.Count -gt 0) { $validSamples[0].FD } else { 0 }
    $fdEnd   = if ($validSamples.Count -gt 0) { $validSamples[-1].FD } else { 0 }
    $maxSwap = if ($validSamples.Count -gt 0) { ($validSamples | Measure-Object -Property Swap -Maximum).Maximum } else { 0 }
    $dbMatch = ($dbBefore -eq $dbAfter)

    $report = @"
============================================================
K11C 智能人脸门禁 Day 27 全链路稳定性压测审计报告
============================================================
测试时长      : $([int]((Get-Date) - $startTime).TotalSeconds) 秒 (采样 $($samples.Count) 次)
固件与安全域  : $buildId | SELinux: $enforce | Zone0: $zone0Type

[1. 热稳态与算力]
- 峰值温度     : $maxTemp °C  (红线 < 75°C)
- CPU 最低主频 : $minCPU MHz (红线 1800 MHz 无降频)

[2. 内存与句柄防泄漏]
- App PSS      : 初始 $pssInit MB -> 结束 $pssEnd MB (峰值 $pssMax MB, 差值 $([math]::Round($pssEnd - $pssInit, 1)) MB)
- Open FDs     : 初始 $fdInit -> 结束 $fdEnd (差值 $($fdEnd - $fdInit))
- Max SWAP     : $maxSwap KB (红线 0 KB)

[3. 内核 / 安全 / 崩溃零异常审计]
- dmesg avc:denied  : $($avcDmesg.Count) 条
- logcat avc:denied : $($avcLogcat.Count) 条
- Kernel Oops/Trace : $($oopsHits.Count) 条
- App FATAL / ANR   : $($fatalHits.Count) 条

[4. 业务与硬件联动统计]
- K11C_GATE 关键日志 : $($gateHits.Count) 条
- K11C_SERVO_JNI 动作: $($servoActs.Count) 条
- PIR IRQ (Before)  : $pirBefore
- PIR IRQ (After)   : $pirAfter

[5. 数据完整性]
- FaceDB 一致性     : $dbMatch
- SHA-256 (After)   : $dbAfter

归档目录: $outDir
============================================================
"@
    $report | Set-Content -Path $reportPath -Encoding UTF8
    Write-Host $report -ForegroundColor White
}
