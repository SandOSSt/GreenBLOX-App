$ErrorActionPreference = "Stop"

$engine = if ($env:GREENBLOX_NATIVE_ENGINE_EXE) {
    $env:GREENBLOX_NATIVE_ENGINE_EXE
} else {
    Join-Path $PSScriptRoot "..\build\GreenBloxNativeEngine.exe"
}
$sample = Join-Path $PSScriptRoot "..\examples\sample-studio-project.json"
$texturedSample = Join-Path $env:TEMP "greenblox-native-engine-textured-import-$PID.json"
$dynamicSample = Join-Path $env:TEMP "greenblox-native-engine-dynamic-body-$PID.json"
$objFixture = Join-Path $PSScriptRoot "fixtures\test-pyramid.obj"
$glbFixture = Join-Path $env:TEMP "greenblox-native-engine-test-$PID.glb"
$plyFixture = Join-Path $env:TEMP "greenblox-native-engine-test-$PID.ply"
$gltfFixture = Join-Path $env:TEMP "greenblox-native-engine-test-$PID.gltf"
$visualHoldSeconds = 0
if ($env:GREENBLOX_NATIVE_SMOKE_VISUAL_HOLD_SECONDS) {
    if ($env:GREENBLOX_NATIVE_SMOKE_VISUAL_HOLD_SECONDS -notmatch '^\d+$') {
        throw "GREENBLOX_NATIVE_SMOKE_VISUAL_HOLD_SECONDS must be an integer from 1 to 120."
    }
    $visualHoldSeconds = [int]$env:GREENBLOX_NATIVE_SMOKE_VISUAL_HOLD_SECONDS
    if ($visualHoldSeconds -lt 1 -or $visualHoldSeconds -gt 120) {
        throw "GREENBLOX_NATIVE_SMOKE_VISUAL_HOLD_SECONDS must be an integer from 1 to 120."
    }
}
$port = 0
$previousApiUrl = $env:GREENBLOX_STUDIO_URL
$previousPort = $env:GREENBLOX_STUDIO_PORT
$previousErrorLog = $env:GREENBLOX_NATIVE_ERROR_LOG
$previousHudOverlay = $env:GREENBLOX_NATIVE_HUD_OVERLAY
$errorLog = Join-Path $env:TEMP "greenblox-native-engine-smoke-error-$PID.log"
Remove-Item $errorLog -ErrorAction SilentlyContinue
$env:GREENBLOX_NATIVE_ERROR_LOG = $errorLog
$env:GREENBLOX_NATIVE_HUD_OVERLAY = "0"
Add-Type -TypeDefinition 'using System; using System.Runtime.InteropServices; public static class NativeEngineSmokeInput { [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr window, uint message, IntPtr wParam, IntPtr lParam); }'

function New-TestGlb {
    $json = '{"asset":{"version":"2.0"},"buffers":[{"byteLength":36}],"bufferViews":[{"buffer":0,"byteLength":36}],"accessors":[{"bufferView":0,"componentType":5126,"count":3,"type":"VEC3"}],"meshes":[{"primitives":[{"attributes":{"POSITION":0}}]}],"nodes":[{"mesh":0},{"name":"COL_TestProxy","mesh":0}],"scenes":[{"nodes":[0,1]}]}'
    $jsonChunk = [System.Collections.Generic.List[byte]]::new()
    $jsonChunk.AddRange([System.Text.Encoding]::UTF8.GetBytes($json))
    while (($jsonChunk.Count % 4) -ne 0) { $jsonChunk.Add([byte]0x20) }

    $binaryStream = [System.IO.MemoryStream]::new()
    $binaryWriter = [System.IO.BinaryWriter]::new($binaryStream)
    foreach ($value in [single[]]@(0, 0, 0, 1, 0, 0, 0, 1, 0)) {
        $binaryWriter.Write([single]$value)
    }
    $binaryWriter.Flush()
    $binaryChunk = $binaryStream.ToArray()
    $binaryWriter.Dispose()
    $binaryStream.Dispose()

    $fileStream = [System.IO.MemoryStream]::new()
    $fileWriter = [System.IO.BinaryWriter]::new($fileStream)
    $fileWriter.Write([uint32]0x46546C67)
    $fileWriter.Write([uint32]2)
    $fileWriter.Write([uint32](12 + 8 + $jsonChunk.Count + 8 + $binaryChunk.Length))
    $fileWriter.Write([uint32]$jsonChunk.Count)
    $fileWriter.Write([uint32]0x4E4F534A)
    $fileWriter.Write([byte[]]$jsonChunk.ToArray())
    $fileWriter.Write([uint32]$binaryChunk.Length)
    $fileWriter.Write([uint32]0x004E4942)
    $fileWriter.Write([byte[]]$binaryChunk)
    $fileWriter.Flush()
    $result = $fileStream.ToArray()
    $fileWriter.Dispose()
    $fileStream.Dispose()
    return ,$result
}

function New-TestGltf {
    $binaryStream = [System.IO.MemoryStream]::new()
    $binaryWriter = [System.IO.BinaryWriter]::new($binaryStream)
    foreach ($value in [single[]]@(0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0, 1)) {
        $binaryWriter.Write([single]$value)
    }
    foreach ($value in [single[]]@(0, 0, 1, 0, 0, 1, 1, 1)) {
        $binaryWriter.Write([single]$value)
    }
    foreach ($value in [uint16[]]@(0, 2, 1, 0, 1, 3, 1, 2, 3, 2, 0, 3)) {
        $binaryWriter.Write([uint16]$value)
    }
    $binaryWriter.Flush()
    $bufferBase64 = [Convert]::ToBase64String($binaryStream.ToArray())
    $binaryWriter.Dispose()
    $binaryStream.Dispose()
    $pngBase64 = "iVBORw0KGgoAAAANSUhEUgAAAAIAAAACCAIAAAD91JpzAAAADUlEQVR42mNkYPj/nwABKwABYy7dEwAAAABJRU5ErkJggg=="
    return '{"asset":{"version":"2.0"},"buffers":[{"byteLength":104,"uri":"data:application/octet-stream;base64,' +
        $bufferBase64 + '"}],"bufferViews":[{"buffer":0,"byteLength":48},{"buffer":0,"byteOffset":48,"byteLength":32},{"buffer":0,"byteOffset":80,"byteLength":24}],' +
        '"accessors":[{"bufferView":0,"componentType":5126,"count":4,"type":"VEC3"},{"bufferView":1,"componentType":5126,"count":4,"type":"VEC2"},{"bufferView":2,"componentType":5123,"count":12,"type":"SCALAR"}],' +
        '"images":[{"uri":"data:image/png;base64,' + $pngBase64 + '"},{"uri":"data:image/png;base64,' + $pngBase64 + '"}],"textures":[{"source":0},{"source":1}],' +
        '"materials":[{"pbrMetallicRoughness":{"baseColorTexture":{"index":0}}},{"pbrMetallicRoughness":{"baseColorTexture":{"index":1}}},{}],' +
        '"meshes":[{"primitives":[{"attributes":{"POSITION":0,"TEXCOORD_0":1},"indices":2,"material":0},{"attributes":{"POSITION":0,"TEXCOORD_0":1},"indices":2,"material":1},{"attributes":{"POSITION":0,"TEXCOORD_0":1},"indices":2}]}],"nodes":[{"mesh":0}],"scenes":[{"nodes":[0]}]}'
}

function Stop-TestServer($job, [int]$listenPort) {
    if (-not $job) { return }
    if ($job.State -eq "Running" -and $listenPort -gt 0) {
        try {
            $request = [System.Net.HttpWebRequest]::Create(
                "http://127.0.0.1:$listenPort/__shutdown")
            $request.Method = "GET"
            $request.Timeout = 2000
            $response = $request.GetResponse()
            $response.Close()
        } catch {
            if ($job.State -eq "Running") {
                Write-Warning "Could not request fixture server shutdown: $($_.Exception.Message)"
            }
        }
        $completed = Wait-Job -Job $job -Timeout 5
        if (-not $completed) {
            Stop-Job -Job $job -ErrorAction SilentlyContinue
            throw "Fixture server did not stop after the shutdown request."
        }
    }
    if ($job.State -eq "Running") {
        Stop-Job -Job $job -ErrorAction SilentlyContinue
    }
    Remove-Job -Job $job -Force -ErrorAction SilentlyContinue
}

$glbBytes = New-TestGlb
[System.IO.File]::WriteAllBytes($glbFixture, $glbBytes)
$plyText = @"
ply
format ascii 1.0
element vertex 8
property float x
property float y
property float z
element face 6
property list uchar int vertex_indices
end_header
0 0 0
1 0 0
1 1 0
0 1 0
0 0 1
1 0 1
1 1 1
0 1 1
4 0 3 2 1
4 4 5 6 7
4 0 1 5 4
4 1 2 6 5
4 2 3 7 6
4 3 0 4 7
"@
[System.IO.File]::WriteAllText(
    $plyFixture,
    $plyText,
    (New-Object System.Text.UTF8Encoding($false)))
[System.IO.File]::WriteAllText(
    $gltfFixture,
    (New-TestGltf),
    (New-Object System.Text.UTF8Encoding($false)))

function Test-DemoPlayerMode {
    $demoProcess = Start-Process -FilePath $engine -PassThru
    try {
        $demoDeadline = [DateTime]::UtcNow.AddSeconds(30)
        do {
            Start-Sleep -Milliseconds 100
            $demoProcess.Refresh()
            if ($demoProcess.HasExited) {
                throw "Demo scene exited before opening (exit code $($demoProcess.ExitCode))."
            }
        } while (
            ($demoProcess.MainWindowTitle -notmatch "Native renderer test scene" -or
             $demoProcess.MainWindowTitle -notmatch "[1-9]\d* FPS") -and
            [DateTime]::UtcNow -lt $demoDeadline
        )
        if ($demoProcess.MainWindowTitle -notmatch "Native renderer test scene") {
            throw "Demo scene did not become ready: $($demoProcess.MainWindowTitle)"
        }
        if (-not [NativeEngineSmokeInput]::PostMessage(
            $demoProcess.MainWindowHandle, 0x0100, [IntPtr]80, [IntPtr]1)) {
            throw "Could not enter player mode in the demo scene."
        }
        Start-Sleep -Seconds 2
        $demoProcess.Refresh()
        if ($demoProcess.MainWindowTitle -notmatch "Player mode" -or
            $demoProcess.MainWindowTitle -notmatch "Deaths: 0") {
            throw "Demo player did not remain on the floor: $($demoProcess.MainWindowTitle)"
        }
        Write-Output "Native demo floor/player smoke test passed."
    } finally {
        $demoProcess.Refresh()
        if (-not $demoProcess.HasExited) {
            Stop-Process -Id $demoProcess.Id -Force
        }
    }
}

function Test-DynamicBodyImport {
    param([string]$modelUrl, [switch]$usePrimitiveBall, [switch]$testInactiveSimulation)
    $project = Get-Content -LiteralPath $sample -Raw | ConvertFrom-Json
    $ground = $project.sceneData.rootEntities |
        Where-Object { $_.name -eq "Ground" } |
        Select-Object -First 1
    if (-not $ground) {
        throw "The dynamic-body fixture is missing its ground."
    }
    $useModelProxy = $serverReady -and -not $usePrimitiveBall
    $dynamicMesh = if ($useModelProxy) {
        [pscustomobject]@{
            type = "Mesh"
            geometry = "custom"
            modelUrl = $modelUrl
            color = "#ff8800"
        }
    } else {
        [pscustomobject]@{
            type = "Mesh"
            geometry = "Enum.PartType.Ball"
            color = "#ff8800"
        }
    }
    $project.title = "Native Dynamic Body Test"
    $project.sceneData.rootEntities = @(
        $ground,
        [pscustomobject]@{
            id = "smoke-dynamic-body"
            name = "Dynamic Body"
            service = "Workspace"
            components = @(
                [pscustomobject]@{
                    type = "Transform"
                    position = [pscustomobject]@{ x = 0; y = 8; z = 0 }
                    scale = [pscustomobject]@{ x = 1; y = 1; z = 1 }
                    rotation = [pscustomobject]@{ x = 0; y = 0; z = 0 }
                },
                $dynamicMesh,
                [pscustomobject]@{
                    type = "RigidBody"
                    mass = 2
                    bounciness = 0
                    friction = 0.6
                    useGravity = $true
                },
                [pscustomobject]@{
                    type = "GameplayTrigger"
                    kind = "kill"
                }
            )
            children = @()
        }
    )
    $project | Add-Member -NotePropertyName luaScripts -NotePropertyValue @(
        [pscustomobject]@{
            id = "smoke-heartbeat"
            name = "Heartbeat"
            type = "Script"
            code = "local part = Instance.new('Part')`npart.Name = 'Heartbeat Platform'`npart.Parent = workspace`ngame:GetService('RunService').Heartbeat:Connect(function(dt)`n  part.Position = Vector3.new(0, 6 + dt, 0)`nend)"
        }
    ) -Force
    [System.IO.File]::WriteAllText(
        $dynamicSample,
        ($project | ConvertTo-Json -Depth 100),
        $utf8NoBom)

    $process = Start-Process -FilePath $engine -ArgumentList @("`"$dynamicSample`"") -PassThru
    try {
        $deadline = [DateTime]::UtcNow.AddSeconds(30)
        do {
            Start-Sleep -Milliseconds 100
            $process.Refresh()
            if ($process.HasExited) {
                throw "Dynamic-body project exited before opening (exit code $($process.ExitCode))."
            }
        } while (
            ($process.MainWindowTitle -notmatch "Native Dynamic Body Test" -or
             $process.MainWindowTitle -notmatch "Dynamic bodies: 1" -or
             $process.MainWindowTitle -notmatch "1 gameplay trigger" -or
             $process.MainWindowTitle -notmatch "Heartbeat: [1-9]\d* callbacks" -or
             $process.MainWindowTitle -notmatch "[1-9]\d* FPS") -and
            [DateTime]::UtcNow -lt $deadline
        )
        if ($process.MainWindowTitle -notmatch "Dynamic bodies: 1" -or
            $process.MainWindowTitle -notmatch "1 gameplay trigger" -or
            $process.MainWindowTitle -notmatch "Heartbeat: [1-9]\d* callbacks") {
            $loadError = if (Test-Path $errorLog) {
                (Get-Content $errorLog -Raw).Trim()
            } else {
                "No native import diagnostics were logged."
            }
            throw "Dynamic model '$modelUrl' or Luau Heartbeat was not registered: $($process.MainWindowTitle). $loadError"
        }
        if ($modelUrl.EndsWith(".gltf") -and (Test-Path $errorLog) -and
            (Get-Content $errorLog -Raw) -match "Skipped embedded-gltf://") {
            throw "An embedded glTF material texture failed to load: $(Get-Content $errorLog -Raw)"
        }
        if (-not [NativeEngineSmokeInput]::PostMessage(
                $process.MainWindowHandle, 0x0100, [IntPtr]0x72, [IntPtr]1)) {
            throw "Could not enable collision diagnostics."
        }
        $debugDeadline = [DateTime]::UtcNow.AddSeconds(5)
        do {
            Start-Sleep -Milliseconds 100
            $process.Refresh()
        } while ($process.MainWindowTitle -notmatch "Collision debug ON \(F3\)" -and
            [DateTime]::UtcNow -lt $debugDeadline)
        if ($process.HasExited -or
            $process.MainWindowTitle -notmatch "Collision debug ON \(F3\)") {
            throw "Collision diagnostics did not enable: $($process.MainWindowTitle)"
        }
        Start-Sleep -Seconds 2
        $process.Refresh()
        if ($process.HasExited -or
            $process.MainWindowTitle -notmatch "Dynamic bodies: 1" -or
            $process.MainWindowTitle -notmatch "Collision debug ON \(F3\)" -or
            $process.MainWindowTitle -notmatch "1 gameplay trigger" -or
            $process.MainWindowTitle -notmatch "Heartbeat: [1-9]\d* callbacks") {
            throw "Collision debug, dynamic-body, or Luau Heartbeat simulation did not remain active."
        }
        if ($testInactiveSimulation) {
            if (-not [NativeEngineSmokeInput]::PostMessage(
                    $process.MainWindowHandle, 0x001C, [IntPtr]0, [IntPtr]0)) {
                throw "Could not deactivate the native window for the background-simulation test."
            }
            Start-Sleep -Seconds 1
            $process.Refresh()
            $heartbeat = [regex]::Match($process.MainWindowTitle, "Heartbeat: (\d+) callbacks")
            if (-not $heartbeat.Success) {
                throw "Could not read the Lua Heartbeat count after deactivating the native window."
            }
            $heartbeatBeforeDeactivationCheck = [int]$heartbeat.Groups[1].Value
            $inactiveDeadline = [DateTime]::UtcNow.AddSeconds(5)
            $heartbeatContinued = $false
            do {
                Start-Sleep -Milliseconds 100
                $process.Refresh()
                $heartbeat = [regex]::Match($process.MainWindowTitle, "Heartbeat: (\d+) callbacks")
                $heartbeatContinued = $heartbeat.Success -and
                    [int]$heartbeat.Groups[1].Value -gt $heartbeatBeforeDeactivationCheck
            } while (-not $heartbeatContinued -and
                -not $process.HasExited -and
                [DateTime]::UtcNow -lt $inactiveDeadline)
            if (-not $heartbeatContinued) {
                throw "Lua Heartbeat stopped while the native window was inactive."
            }
        }
        $bodyKind = if ($useModelProxy) { "imported-model proxy" } else { "primitive" }
        $backgroundResult = if ($testInactiveSimulation) {
            " with background simulation"
        } else {
            ""
        }
        Write-Output "Native dynamic $bodyKind rigid-body import/simulation smoke test passed$backgroundResult."
    } finally {
        $process.Refresh()
        if (-not $process.HasExited) {
            Stop-Process -Id $process.Id -Force
        }
        Remove-Item -LiteralPath $dynamicSample -ErrorAction SilentlyContinue
    }
}

$server = $null
$serverReady = $false
$serverStartupError = ""
$serverScript = {
    param($listenPort, $fixturePath, $glbPath, $plyPath, $gltfPath)
    $listener = [System.Net.HttpListener]::new()
    $listener.Prefixes.Add("http://127.0.0.1:$listenPort/")
    $listener.Start()
    Write-Output "ready"
    while ($listener.IsListening) {
        $context = $listener.GetContext()
        $shutdown = $context.Request.Url.AbsolutePath -eq "/__shutdown"
        if ($shutdown) {
            $context.Response.StatusCode = 204
        } elseif ($context.Request.Url.AbsolutePath -eq "/api/models/3.obj") {
            $bytes = [System.IO.File]::ReadAllBytes($fixturePath)
            $context.Response.StatusCode = 200
            $context.Response.ContentType = "model/obj"
            $context.Response.ContentLength64 = $bytes.Length
            $context.Response.OutputStream.Write($bytes, 0, $bytes.Length)
        } elseif ($context.Request.Url.AbsolutePath -eq "/api/models/4.glb") {
            $bytes = [System.IO.File]::ReadAllBytes($glbPath)
            $context.Response.StatusCode = 200
            $context.Response.ContentType = "model/gltf-binary"
            $context.Response.ContentLength64 = $bytes.Length
            $context.Response.OutputStream.Write($bytes, 0, $bytes.Length)
        } elseif ($context.Request.Url.AbsolutePath -eq "/api/models/5.ply") {
            $bytes = [System.IO.File]::ReadAllBytes($plyPath)
            $context.Response.StatusCode = 200
            $context.Response.ContentType = "application/octet-stream"
            $context.Response.ContentLength64 = $bytes.Length
            $context.Response.OutputStream.Write($bytes, 0, $bytes.Length)
        } elseif ($context.Request.Url.AbsolutePath -eq "/api/models/6.gltf") {
            $bytes = [System.IO.File]::ReadAllBytes($gltfPath)
            $context.Response.StatusCode = 200
            $context.Response.ContentType = "model/gltf+json"
            $context.Response.ContentLength64 = $bytes.Length
            $context.Response.OutputStream.Write($bytes, 0, $bytes.Length)
        } elseif ($context.Request.Url.AbsolutePath -eq "/api/textures/7") {
            $pngBase64 = "iVBORw0KGgoAAAANSUhEUgAAAAIAAAACCAIAAAD91JpzAAAADUlEQVR42mNkYPj/nwABKwABYy7dEwAAAABJRU5ErkJggg=="
            $bytes = [Convert]::FromBase64String($pngBase64)
            $context.Response.StatusCode = 200
            $context.Response.ContentType = "image/png"
            $context.Response.ContentLength64 = $bytes.Length
            $context.Response.OutputStream.Write($bytes, 0, $bytes.Length)
        } elseif ($context.Request.Url.AbsolutePath -eq "/api/textures/8") {
            $bytes = [System.Text.Encoding]::UTF8.GetBytes("invalid image fixture")
            $context.Response.StatusCode = 200
            $context.Response.ContentType = "image/png"
            $context.Response.ContentLength64 = $bytes.Length
            $context.Response.OutputStream.Write($bytes, 0, $bytes.Length)
        } else {
            $context.Response.StatusCode = 404
        }
        $context.Response.Close()
        if ($shutdown) {
            $listener.Stop()
            break
        }
    }
}

try {
    $texturedProject = Get-Content -LiteralPath $sample -Raw | ConvertFrom-Json
    $sphereMeshCount = 0
    foreach ($entity in $texturedProject.sceneData.rootEntities) {
        foreach ($mesh in @($entity.components | Where-Object { $_.type -eq "Mesh" })) {
            if ($mesh.geometry -eq "sphere") {
                $mesh.geometry = "Enum.PartType.Ball"
                $sphereMeshCount++
            }
        }
    }
    if ($sphereMeshCount -eq 0) {
        throw "The Studio import fixture has no sphere meshes for the Ball alias smoke test."
    }
    $terrainPart = $texturedProject.sceneData.rootEntities |
        Where-Object { $_.name -eq "Terrain Patch" } |
        Select-Object -First 1
    if (-not $terrainPart) {
        throw "The Studio import fixture is missing its terrain-texture target."
    }
    $terrainMesh = $terrainPart.components |
        Where-Object { $_.type -eq "Mesh" } |
        Select-Object -First 1
    if (-not $terrainMesh) {
        throw "The Studio import fixture's terrain target is missing its Mesh component."
    }
    $groundPart = $texturedProject.sceneData.rootEntities |
        Where-Object { $_.name -eq "Ground" } |
        Select-Object -First 1
    $coinPart = $texturedProject.sceneData.rootEntities |
        Where-Object { $_.name -eq "Gameplay Coin" } |
        Select-Object -First 1
    $blueBlock = $texturedProject.sceneData.rootEntities |
        Where-Object { $_.name -eq "Blue Block" } |
        Select-Object -First 1
    if (-not $groundPart -or -not $coinPart -or -not $blueBlock) {
        throw "The Studio import fixture is missing its ground, coin, or blue block."
    }
    $groundTransform = $groundPart.components |
        Where-Object { $_.type -eq "Transform" } |
        Select-Object -First 1
    $coinTransform = $coinPart.components |
        Where-Object { $_.type -eq "Transform" } |
        Select-Object -First 1
    $blueBlockTransform = $blueBlock.components |
        Where-Object { $_.type -eq "Transform" } |
        Select-Object -First 1
    if (-not $groundTransform -or -not $coinTransform -or -not $blueBlockTransform) {
        throw "The Studio import fixture is missing a required Transform component."
    }
    $groundPart |
        Add-Member -NotePropertyName className -NotePropertyValue "SpawnLocation" -Force
    $coinTransform.position.x = $groundTransform.position.x
    $coinTransform.position.y = $groundTransform.position.y + $groundTransform.scale.y * 0.5 + 1.25
    $coinTransform.position.z = $groundTransform.position.z
    $blueBlockTransform.position.x = 8
    $texturedProject.sceneData.environment |
        Add-Member -NotePropertyName skyboxUrl -NotePropertyValue "/api/textures/7" -Force
    $texturedProject.sceneData.environment |
        Add-Member -NotePropertyName timeOfDay -NotePropertyValue 12.25 -Force
    $texturedProject.sceneData.environment |
        Add-Member -NotePropertyName latitude -NotePropertyValue -2.5 -Force
    $texturedProject.sceneData.environment |
        Add-Member -NotePropertyName shadowsEnabled -NotePropertyValue $true -Force
    $texturedProject.sceneData.environment |
        Add-Member -NotePropertyName fogEnabled -NotePropertyValue $true -Force
    $texturedProject.sceneData.environment |
        Add-Member -NotePropertyName fogDensity -NotePropertyValue 0.004 -Force
    $texturedProject.sceneData.environment |
        Add-Member -NotePropertyName volumetricLighting -NotePropertyValue $true -Force
    $texturedProject.sceneData.environment |
        Add-Member -NotePropertyName enableBloom -NotePropertyValue $true -Force
    $texturedProject.sceneData.environment |
        Add-Member -NotePropertyName bloomIntensity -NotePropertyValue 0.65 -Force
    $texturedProject.sceneData.environment |
        Add-Member -NotePropertyName bloomThreshold -NotePropertyValue 1.2 -Force
    $texturedProject.sceneData.environment |
        Add-Member -NotePropertyName enableSSAO -NotePropertyValue $true -Force
    $texturedProject.sceneData.environment |
        Add-Member -NotePropertyName ssaoIntensity -NotePropertyValue 0.55 -Force
    $texturedProject.sceneData.environment |
        Add-Member -NotePropertyName volumetricIntensity -NotePropertyValue 0.8 -Force
    $texturedProject.sceneData.environment |
        Add-Member -NotePropertyName volumetricAnisotropy -NotePropertyValue 0.3 -Force
    $texturedProject.sceneData.environment |
        Add-Member -NotePropertyName playerColors -NotePropertyValue ([pscustomobject]@{
            head = "#ffcc00"
            torso = "#2255aa"
            leftArm = "#eeaa22"
            rightArm = "#eeaa22"
            leftLeg = "#336633"
            rightLeg = "#336633"
            shirt = "#114488"
        }) -Force
    $texturedProject.sceneData.environment |
        Add-Member -NotePropertyName playerEquipment -NotePropertyValue ([pscustomobject]@{
            version = 1
            items = @(
                [pscustomobject]@{
                    id = 7101
                    type = "hat"
                    data = [pscustomobject]@{ attach = "head"; shape = "crown"; color = "#FFD700" }
                },
                [pscustomobject]@{
                    id = 7202
                    type = "gear"
                    data = [pscustomobject]@{ attach = "rightArm"; gearType = "sword"; color = "#CC3344" }
                },
                [pscustomobject]@{
                    id = 7303
                    type = "accessory"
                    data = [pscustomobject]@{
                        attach = "torso"
                        modelFormat = "gltf"
                        modelData = [Convert]::ToBase64String(
                            [System.IO.File]::ReadAllBytes($gltfFixture))
                    }
                },
                [pscustomobject]@{
                    id = 7404
                    type = "accessory"
                    data = [pscustomobject]@{ attach = "unknown" }
                }
            )
        }) -Force
    $texturedProject.sceneData.rootEntities += [pscustomobject]@{
        id = "smoke-water-surface"
        name = "Animated Water Surface"
        service = "Workspace"
        components = @(
            [pscustomobject]@{
                type = "Transform"
                position = [pscustomobject]@{ x = 0; y = -2; z = 0 }
                scale = [pscustomobject]@{ x = 8; y = 1; z = 8 }
            },
            [pscustomobject]@{
                type = "Mesh"
                geometry = "plane"
                color = "#0284c7"
                material = "water"
                transparency = 0.25
            }
        )
        children = @()
    }
    $objModel = $texturedProject.sceneData.rootEntities |
        Where-Object { $_.components | Where-Object { $_.type -eq "Mesh" -and $_.geometry -eq "custom" } } |
        Select-Object -First 1
    if (-not $objModel) {
        throw "The Studio import fixture is missing its OBJ model to clone."
    }
    $glbModel = $objModel | ConvertTo-Json -Depth 100 | ConvertFrom-Json
    $glbModel.id = "smoke-glb-model"
    $glbModel.name = "GLB Import Test"
    $glbTransform = $glbModel.components |
        Where-Object { $_.type -eq "Transform" } |
        Select-Object -First 1
    $glbMesh = $glbModel.components |
        Where-Object { $_.type -eq "Mesh" -and $_.geometry -eq "custom" } |
        Select-Object -First 1
    if (-not $glbTransform -or -not $glbMesh) {
        throw "The GLB import fixture clone is missing its Transform or Mesh component."
    }
    $glbTransform.position.x += 6
    $glbMesh | Add-Member -NotePropertyName modelUrl -NotePropertyValue "/api/models/4.glb" -Force
    $glbMesh | Add-Member -NotePropertyName transparency -NotePropertyValue 0.35 -Force
    $texturedProject.sceneData.rootEntities += $glbModel
    $terrainMesh | Add-Member -NotePropertyName textureUrl -NotePropertyValue "/api/textures/7" -Force
    $texturedPart = $texturedProject.sceneData.rootEntities |
        Where-Object { $_.name -eq "Blue Block" } |
        Select-Object -First 1
    if (-not $texturedPart) {
        throw "The Studio import fixture is missing its standard textured-part target."
    }
    $texturedMesh = $texturedPart.components |
        Where-Object { $_.type -eq "Mesh" } |
        Select-Object -First 1
    if (-not $texturedMesh) {
        throw "The Studio import fixture's textured-part target is missing its Mesh component."
    }
    $texturedMesh | Add-Member -NotePropertyName textureUrl -NotePropertyValue "/api/textures/7" -Force
    $texturedMesh | Add-Member -NotePropertyName textureTiling -NotePropertyValue ([pscustomobject]@{
        u = 4
        v = 3
    }) -Force
    $texturedMesh | Add-Member -NotePropertyName textureOffset -NotePropertyValue ([pscustomobject]@{
        u = 0.125
        v = -0.25
    }) -Force
    $texturedMesh | Add-Member -NotePropertyName textureTint -NotePropertyValue "#80c0ff" -Force
    $texturedMesh | Add-Member -NotePropertyName normalMapUrl -NotePropertyValue "/api/textures/7" -Force
    $texturedMesh | Add-Member -NotePropertyName roughnessMapUrl -NotePropertyValue "/api/textures/7" -Force
    $texturedMesh | Add-Member -NotePropertyName metalnessMapUrl -NotePropertyValue "/api/textures/7" -Force
    $texturedMesh | Add-Member -NotePropertyName emissiveMapUrl -NotePropertyValue "/api/textures/8" -Force
    $texturedMesh | Add-Member -NotePropertyName emissive -NotePropertyValue "#ff44cc" -Force
    $texturedMesh | Add-Member -NotePropertyName emissiveIntensity -NotePropertyValue 3 -Force
    $blueBlock.components += @(
        [pscustomobject]@{
            type = "ParticleEmitter"
            rate = 12
            speed = 1.5
            lifetime = 1.5
            startColor = "#ffcc66"
            endColor = "#ff4488"
            size = 0.2
            startSize = 0.3
            endSize = 0.05
            shape = "sphere"
            active = $true
            gravity = -1
            drag = 0.1
            spreadAngle = 45
            maxParticles = 48
            seed = 42
            blendMode = "additive"
            emissiveIntensity = 1.2
        }
    )
    $coinPart.components += @(
        [pscustomobject]@{
            type = "ParticleEmitter"
            rate = 8
            speed = 2
            lifetime = 1
            startColor = "#88ddff"
            endColor = "#2266aa"
            size = 0.15
            shape = "cone"
            active = $true
            gravity = -9.8
            spreadAngle = 10
            blendMode = "alpha"
            seed = 7
        }
    )
    $groundPart.components += @(
        [pscustomobject]@{
            type = "ParticleEmitter"
            rate = 6
            speed = 0.5
            lifetime = 0.8
            startColor = "#aaff88"
            endColor = "#338844"
            size = 0.1
            shape = "box"
            active = $true
            gravity = -2
            maxParticles = 8
            seed = 19
        }
    )
    $texturedProject | Add-Member -NotePropertyName luaScripts -NotePropertyValue @(
        [pscustomobject]@{
            id = "smoke-startup"
            name = "NativeStartup.lua"
            type = "Script"
            path = "ServerScriptService"
            code = "local module = require(script.Parent.UnusedModule)`nassert(module.answer == 42, 'ModuleScript require failed')`nlocal workspace = game:GetService('Workspace')`nlocal block = workspace:FindFirstChild('Blue Block')`nassert(block ~= nil, 'Workspace lookup failed')`nlocal platform = Instance.new('Part')`nplatform.Name = 'Luau Platform'`nplatform.Position = Vector3.new(0, 3, 0)`nplatform.Size = Vector3.new(8, 1, 8)`nplatform.Color = Color3.fromRGB(0, 255, 0)`nplatform.Parent = workspace`nprint('Native startup script created', platform.Name)"
        }
        [pscustomobject]@{
            id = "smoke-module"
            name = "UnusedModule"
            type = "ModuleScript"
            path = "ServerScriptService"
            code = "return { answer = 42 }"
        }
    ) -Force
    foreach ($entity in $texturedProject.sceneData.rootEntities) {
        $mesh = $entity.components |
            Where-Object { $_.type -eq "Mesh" -and $_.geometry -eq "custom" } |
            Select-Object -First 1
        if ($mesh) {
            $mesh | Add-Member -NotePropertyName normalMapUrl -NotePropertyValue "/api/textures/7" -Force
            $mesh | Add-Member -NotePropertyName roughnessMapUrl -NotePropertyValue "/api/textures/7" -Force
            $mesh | Add-Member -NotePropertyName metalnessMapUrl -NotePropertyValue "/api/textures/7" -Force
            $mesh | Add-Member -NotePropertyName emissiveMapUrl -NotePropertyValue "/api/textures/7" -Force
        }
    }
    $utf8NoBom = New-Object System.Text.UTF8Encoding($false)
    [System.IO.File]::WriteAllText(
        $texturedSample,
        ($texturedProject | ConvertTo-Json -Depth 100),
        $utf8NoBom)

    if ($env:GREENBLOX_NATIVE_SMOKE_OFFLINE -eq "1") {
        $serverStartupError = "offline smoke mode was requested"
    } else {
        for ($attempt = 0; $attempt -lt 8 -and -not $serverReady; $attempt++) {
            $portProbe = [System.Net.Sockets.TcpListener]::new([System.Net.IPAddress]::Loopback, 0)
            try {
                $portProbe.Start()
            } catch {
                $serverStartupError = $_.Exception.Message
                break
            }
            $port = ([System.Net.IPEndPoint]$portProbe.LocalEndpoint).Port
            $portProbe.Stop()
            $env:GREENBLOX_STUDIO_PORT = "$port"
            $env:GREENBLOX_STUDIO_URL = "http://127.0.0.1:$port"
            $server = Start-Job -ArgumentList $port, $objFixture, $glbFixture, $plyFixture, $gltfFixture -ScriptBlock $serverScript
            $serverDeadline = [DateTime]::UtcNow.AddSeconds(5)
            while (-not $serverReady -and [DateTime]::UtcNow -lt $serverDeadline) {
                try {
                    $serverOutput = Receive-Job -Job $server -Keep -ErrorAction Stop
                    $serverReady = @($serverOutput | Where-Object { $_ -eq "ready" }).Count -gt 0
                } catch {
                    $serverStartupError = $_.Exception.Message
                    break
                }
                if ($server.State -eq "Failed") {
                    $serverStartupError = (Receive-Job -Job $server -Keep 2>&1 | Out-String).Trim()
                    break
                }
                if (-not $serverReady) { Start-Sleep -Milliseconds 100 }
            }
            if (-not $serverReady) {
                Stop-TestServer $server $port
                $server = $null
            }
        }
    }
    if (-not $serverReady) {
        $env:GREENBLOX_STUDIO_PORT = ""
        $env:GREENBLOX_STUDIO_URL = ""
        $texturedProject.sceneData.environment.PSObject.Properties.Remove("skyboxUrl")
        $texturedProject.sceneData.rootEntities = @($texturedProject.sceneData.rootEntities |
            Where-Object {
                -not ($_.components | Where-Object { $_.type -eq "Mesh" -and $_.geometry -eq "custom" })
            })
        foreach ($entity in $texturedProject.sceneData.rootEntities) {
            foreach ($component in $entity.components) {
                if ($component.type -eq "Mesh") {
                    foreach ($key in @(
                        "textureUrl", "normalMapUrl", "roughnessMapUrl", "metalnessMapUrl", "emissiveMapUrl"
                    )) {
                        $component.PSObject.Properties.Remove($key)
                    }
                }
            }
        }
        [System.IO.File]::WriteAllText(
            $texturedSample,
            ($texturedProject | ConvertTo-Json -Depth 100),
            $utf8NoBom)
        $process = Start-Process -FilePath $engine -ArgumentList @("`"$texturedSample`"") -PassThru
        try {
            $deadline = [DateTime]::UtcNow.AddSeconds(30)
            do {
                Start-Sleep -Milliseconds 200
                $process.Refresh()
                if ($process.HasExited) {
                    $loadError = if (Test-Path $errorLog) {
                        Get-Content $errorLog -Raw
                    } else {
                        "No import error details were logged."
                    }
                    throw "Offline engine import exited with code $($process.ExitCode): $loadError"
                }
            } while (
                ($process.MainWindowTitle -notmatch "Native Engine Studio Import Test" -or
                 $process.MainWindowTitle -notmatch "3 particle emitters" -or
                 $process.MainWindowTitle -notmatch "Avatar equipment: 3 items" -or
                 $process.MainWindowTitle -notmatch "Avatar material sections: 3" -or
                 $process.MainWindowTitle -notmatch "Avatar equipment warnings: 1" -or
                 $process.MainWindowTitle -notmatch "Lua: 1 run, 0 failed, 1 skipped, 1 Lua parts" -or
                 ($visualHoldSeconds -eq 0 -and
                  $process.MainWindowTitle -notmatch "[1-9]\d* FPS")) -and
                [DateTime]::UtcNow -lt $deadline
            )
            $title = $process.MainWindowTitle
            if ($title -notmatch "Native Engine Studio Import Test" -or
                $title -notmatch "3 particle emitters" -or
                $title -notmatch "Avatar equipment: 3 items" -or
                $title -notmatch "Avatar material sections: 3" -or
                $title -notmatch "Avatar equipment warnings: 1" -or
                $title -notmatch "Lua: 1 run, 0 failed, 1 skipped, 1 Lua parts" -or
                ($visualHoldSeconds -eq 0 -and $title -notmatch "[1-9]\d* FPS")) {
                throw "Unexpected offline engine import state: $title"
            }
            Write-Output "Offline Studio and Luau import smoke test passed: $title"
            if ($visualHoldSeconds -gt 0) {
                Write-Output "Keeping the scene open for $visualHoldSeconds seconds for visual inspection."
                Start-Sleep -Seconds $visualHoldSeconds
            }
            if (-not [NativeEngineSmokeInput]::PostMessage(
                $process.MainWindowHandle, 0x0100, [IntPtr]80, [IntPtr]1)) {
                throw "Could not enter player mode for the offline avatar-render smoke test."
            }
            $playerDeadline = [DateTime]::UtcNow.AddSeconds(5)
            do {
                Start-Sleep -Milliseconds 100
                $process.Refresh()
                $playerReady = $process.MainWindowTitle -match "Player mode"
            } while (-not $playerReady -and [DateTime]::UtcNow -lt $playerDeadline)
            if (-not $playerReady) {
                throw "The offline engine did not enter player mode: $($process.MainWindowTitle)"
            }
            Start-Sleep -Milliseconds 250
            Write-Output "Offline R6 avatar animation/render smoke test passed."
            if (-not [NativeEngineSmokeInput]::PostMessage(
                $process.MainWindowHandle, 0x0100, [IntPtr]80, [IntPtr]1)) {
                throw "Could not restore free-camera mode after the offline avatar-render smoke test."
            }
        } finally {
            $process.Refresh()
            if (-not $process.HasExited) {
                Stop-Process -Id $process.Id -Force
            }
        }
        Write-Output "Texture/model HTTP smoke checks were skipped because the local test server could not bind: $serverStartupError"
        Test-DynamicBodyImport
        Test-DemoPlayerMode
        return
    }

$process = Start-Process -FilePath $engine -ArgumentList @("`"$texturedSample`"") -PassThru

try {
    $deadline = [DateTime]::UtcNow.AddSeconds(30)
    do {
        Start-Sleep -Milliseconds 200
        $process.Refresh()
        if ($process.HasExited) {
            $loadError = if (Test-Path $errorLog) { Get-Content $errorLog -Raw } else { "No import error details were logged." }
            throw "Engine exited before opening the sample world (exit code $($process.ExitCode)): $loadError"
        }
    } while (
        ($process.MainWindowTitle -notmatch "Native Engine Studio Import Test" -or
         $process.MainWindowTitle -notmatch "3 particle emitters" -or
         $process.MainWindowTitle -notmatch "Avatar equipment: 3 items" -or
         $process.MainWindowTitle -notmatch "Avatar material sections: 3" -or
         $process.MainWindowTitle -notmatch "Avatar equipment warnings: 1" -or
         $process.MainWindowTitle -notmatch "21 parts" -or
         $process.MainWindowTitle -notmatch "11 shape batches" -or
         $process.MainWindowTitle -notmatch "3 lights" -or
         $process.MainWindowTitle -notmatch "2 nested" -or
         $process.MainWindowTitle -notmatch "3 imported models" -or
         $process.MainWindowTitle -notmatch "1 textured group" -or
         $process.MainWindowTitle -notmatch "3 textured batches" -or
         $process.MainWindowTitle -notmatch "2 normal-mapped batches" -or
         $process.MainWindowTitle -notmatch "2 PBR-mapped batches" -or
         $process.MainWindowTitle -notmatch "1 transparent PBR part" -or
         $process.MainWindowTitle -notmatch "sun shadows" -or
         $process.MainWindowTitle -notmatch "panoramic sky" -or
         $process.MainWindowTitle -notmatch "1 terrain collider" -or
         $process.MainWindowTitle -notmatch "[1-9]\d* imported model collision boxes" -or
         $process.MainWindowTitle -notmatch "4 gameplay triggers" -or
         $process.MainWindowTitle -notmatch "Lua: 1 run, 0 failed, 1 skipped, 1 Lua parts" -or
         ($visualHoldSeconds -eq 0 -and
          $process.MainWindowTitle -notmatch "[1-9]\d* FPS")) -and
        [DateTime]::UtcNow -lt $deadline
    )

    $title = $process.MainWindowTitle
    if ($title -notmatch "Native Engine Studio Import Test" -or
        $title -notmatch "3 particle emitters" -or
        $title -notmatch "Avatar equipment: 3 items" -or
        $title -notmatch "Avatar material sections: 3" -or
        $title -notmatch "Avatar equipment warnings: 1" -or
        $title -notmatch "21 parts" -or
        $title -notmatch "11 shape batches" -or
        $title -notmatch "3 lights" -or
        $title -notmatch "2 local shadow lights" -or
        $title -notmatch "2 nested" -or
        $title -notmatch "3 imported models" -or
        $title -notmatch "1 textured group" -or
        $title -notmatch "3 textured batches" -or
        $title -notmatch "2 normal-mapped batches" -or
        $title -notmatch "2 PBR-mapped batches" -or
        $title -notmatch "1 transparent PBR part" -or
        $title -notmatch "sun shadows" -or
        $title -notmatch "panoramic sky" -or
        $title -notmatch "1 terrain collider" -or
        $title -notmatch "[1-9]\d* imported model collision boxes" -or
        $title -notmatch "4 gameplay triggers" -or
        $title -notmatch "Lua: 1 run, 0 failed, 1 skipped, 1 Lua parts" -or
        $title -notmatch "CPU EMA ms C:\d+\.\d+ Lua:\d+\.\d+ Dyn:\d+\.\d+ Submit:\d+\.\d+ Present:\d+\.\d+" -or
        $title -notmatch "\| GPU EMA ms @\d+x\d+ Shadow:\d+\.\d+ Scene:\d+\.\d+ Resolve:\d+\.\d+ Bloom@\d+x\d+:\d+\.\d+ Composite:\d+\.\d+ Total:\d+\.\d+" -or
        ($visualHoldSeconds -eq 0 -and $title -notmatch "[1-9]\d* FPS")) {
        $loadError = if (Test-Path $errorLog) { Get-Content $errorLog -Raw } else { "No import error details were logged." }
        throw "Unexpected engine window title: $title. Import error: $loadError"
    }

    Write-Output "Native engine Studio import smoke test passed: $title"
    if ($visualHoldSeconds -gt 0) {
        Write-Output "Keeping the scene open for $visualHoldSeconds seconds for visual inspection."
        Start-Sleep -Seconds $visualHoldSeconds
    }
    if ($title -notmatch "texture warnings: 1" -or
        -not (Test-Path $errorLog) -or
        (Get-Content $errorLog -Raw) -notmatch "Skipped /api/textures/8 at") {
        throw "The corrupt texture was not safely skipped and logged: $title"
    }
    $startupLog = Get-Content $errorLog -Raw
    if ($startupLog -notmatch "startup: Direct3D initialization completed" -or
        $startupLog -notmatch "startup: engine loading screen shown" -or
        $startupLog -notmatch "startup: Studio project loaded") {
        throw "The native engine startup stages were not recorded in the diagnostic log."
    }

    foreach ($expectedMode in @("Player mode", "Free camera")) {
        if (-not [NativeEngineSmokeInput]::PostMessage($process.MainWindowHandle, 0x0100, [IntPtr]80, [IntPtr]1)) {
            throw "Could not send the player-mode toggle to the engine window."
        }
        $toggleDeadline = [DateTime]::UtcNow.AddSeconds(5)
        do {
            Start-Sleep -Milliseconds 100
            $process.Refresh()
            $modeReady = $process.MainWindowTitle -match [regex]::Escape($expectedMode)
            $coinReady = $expectedMode -ne "Player mode" -or $process.MainWindowTitle -match "Coins: 1"
        } while ((-not $modeReady -or -not $coinReady) -and [DateTime]::UtcNow -lt $toggleDeadline)
        if (-not $modeReady -or -not $coinReady) {
            throw "Expected '$expectedMode' after toggling with P, got: $($process.MainWindowTitle)"
        }
    }

    Write-Output "Native engine player-mode and coin-trigger smoke test passed."
} finally {
    $process.Refresh()
    if (-not $process.HasExited) {
        Stop-Process -Id $process.Id -Force
    }
}
Test-DynamicBodyImport -usePrimitiveBall -testInactiveSimulation
Test-DynamicBodyImport "/api/models/5.ply"
Test-DynamicBodyImport "/api/models/6.gltf"
Test-DemoPlayerMode
} finally {
    if ($server) {
        Stop-TestServer $server $port
    }
    if ($null -eq $previousPort) {
        Remove-Item Env:\GREENBLOX_STUDIO_PORT -ErrorAction SilentlyContinue
    } else {
        $env:GREENBLOX_STUDIO_PORT = $previousPort
    }
    if ($null -eq $previousApiUrl) {
        Remove-Item Env:\GREENBLOX_STUDIO_URL -ErrorAction SilentlyContinue
    } else {
        $env:GREENBLOX_STUDIO_URL = $previousApiUrl
    }
    if ($null -eq $previousErrorLog) {
        Remove-Item Env:\GREENBLOX_NATIVE_ERROR_LOG -ErrorAction SilentlyContinue
    } else {
        $env:GREENBLOX_NATIVE_ERROR_LOG = $previousErrorLog
    }
    if ($null -eq $previousHudOverlay) {
        Remove-Item Env:\GREENBLOX_NATIVE_HUD_OVERLAY -ErrorAction SilentlyContinue
    } else {
        $env:GREENBLOX_NATIVE_HUD_OVERLAY = $previousHudOverlay
    }
    Remove-Item $errorLog -ErrorAction SilentlyContinue
    Remove-Item $texturedSample -ErrorAction SilentlyContinue
    Remove-Item $dynamicSample -ErrorAction SilentlyContinue
    Remove-Item $glbFixture -ErrorAction SilentlyContinue
    Remove-Item $plyFixture -ErrorAction SilentlyContinue
    Remove-Item $gltfFixture -ErrorAction SilentlyContinue
}
