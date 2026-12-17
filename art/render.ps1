# Optional regeneration of the two embedded, pre-rendered PNGs. Requires PowerShell 7.4+.
$ErrorActionPreference="Stop"
Push-Location (Split-Path -Parent $PSScriptRoot)
try {
    New-Item -ItemType Directory -Force build | Out-Null
    g++ -std=c++20 -O3 -ffast-math -static art/press.cpp -o build/press.exe
    if($LASTEXITCODE){throw 'Unable to compile renderer'}
    foreach($name in @('bundle','open')){
        $arguments=@()
        if($name -eq 'open'){$arguments=@('open')}
        .\build\press.exe @arguments | ffmpeg -v error -y -f rawvideo -pix_fmt rgba -s 512x448 -i pipe:0 -frames:v 1 "art/$name.png"
        if($LASTEXITCODE){throw 'Unable to encode PNG'}
    }
}finally{Pop-Location}
