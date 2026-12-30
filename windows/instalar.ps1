# Instala Akaname solo para tu cuenta, sin ser administrador. Para quitarlo: Configuración, Aplicaciones; o -Quitar.
#   powershell -ExecutionPolicy Bypass -File instalar.ps1
param(
    [switch]$Quitar,
    [string]$Destino = "$env:LOCALAPPDATA\Programs\Akaname",
    [string]$Menu = "$env:APPDATA\Microsoft\Windows\Start Menu\Programs",
    [string]$Datos = "$env:LOCALAPPDATA\dev.onilabs.akaname",
    # Para probarlo en una carpeta temporal.
    [switch]$SinRegistro,
    # Abre la app al terminar.
    [switch]$Abrir
)
$ErrorActionPreference = 'Stop'
$key = 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Uninstall\dev.onilabs.akaname'
$link = "$Menu\Akaname.lnk"

if (Get-Process Akaname -ErrorAction SilentlyContinue | Where-Object Path -eq "$Destino\Akaname.exe") { throw 'Akaname está abierto. Ciérralo y vuelve a intentarlo.' }

if ($Quitar) {
    # Solo lo que puso este instalador y lo que guarda la app, por su nombre. Una carpeta con algo más se queda.
    foreach ($f in "$Destino\Akaname.exe", "$Destino\instalar.ps1", $link, "$Datos\disco.bin", "$Datos\bienvenida", "$Datos\actualizacion-fallida", "$Datos\versiones.json") { if (Test-Path -LiteralPath $f -PathType Leaf) { Remove-Item -LiteralPath $f -Force } }
    # La carpeta de trabajo de las actualizaciones, con la versión anterior dentro.
    if (Test-Path -LiteralPath "$Destino\.akaname-actualizacion") { Remove-Item -LiteralPath "$Destino\.akaname-actualizacion" -Recurse -Force }
    foreach ($d in $Destino, $Datos) { if ((Test-Path -LiteralPath $d) -and -not (Get-ChildItem -LiteralPath $d -Force)) { Remove-Item -LiteralPath $d } }
    if (-not $SinRegistro -and (Test-Path $key)) { Remove-Item $key }
    'Akaname ya no está instalado.'
    return
}

$exe = "$PSScriptRoot\Akaname.exe"
if (-not (Test-Path -LiteralPath $exe)) { throw 'Akaname.exe tiene que estar junto a este archivo.' }
New-Item -ItemType Directory -Force $Destino, $Menu | Out-Null
Copy-Item -LiteralPath $exe, $PSCommandPath -Destination $Destino -Force
$shortcut = (New-Object -ComObject WScript.Shell).CreateShortcut($link)
$shortcut.TargetPath = "$Destino\Akaname.exe"
$shortcut.WorkingDirectory = $Destino
$shortcut.Description = 'Mira qué ocupa tu disco y límpialo sin riesgo'
$shortcut.Save()
if (-not $SinRegistro) {
    New-Item $key -Force | Out-Null
    $values = @{
        DisplayName = 'Akaname'; DisplayIcon = "$Destino\Akaname.exe"; Publisher = 'Onilabs'; InstallLocation = $Destino
        DisplayVersion = (Get-Item "$Destino\Akaname.exe").VersionInfo.ProductVersion
        UninstallString = "`"$env:SystemRoot\System32\WindowsPowerShell\v1.0\powershell.exe`" -NoProfile -ExecutionPolicy Bypass -File `"$Destino\instalar.ps1`" -Quitar"
    }
    foreach ($v in $values.GetEnumerator()) { Set-ItemProperty $key $v.Key $v.Value }
    Set-ItemProperty $key EstimatedSize ([int]((Get-Item "$Destino\Akaname.exe").Length / 1KB)) -Type DWord
    Set-ItemProperty $key NoModify 1 -Type DWord
    Set-ItemProperty $key NoRepair 1 -Type DWord
}
"Akaname está en $Destino y en el menú Inicio."
if ($Abrir) { Start-Process -FilePath "$Destino\Akaname.exe" -WorkingDirectory $Destino }
