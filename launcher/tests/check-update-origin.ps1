param([Parameter(Mandatory=$true)][string]$Launcher)
$ErrorActionPreference = 'Stop'
# Run using Windows PowerShell (.NET Framework), the runtime of the shipped launcher.
$assembly = [Reflection.Assembly]::LoadFrom((Resolve-Path -LiteralPath $Launcher).Path)
$method = $assembly.GetType('Atualizacao').GetMethod('MarcarOrigemInternet', [Reflection.BindingFlags]'NonPublic,Static')
$file = [IO.Path]::GetTempFileName()
try {
    $url = 'https://github.com/xPXavierx/bleach-soul-resurreccion-recomp/'
    [IO.File]::WriteAllText($file, 'fixture')
    $method.Invoke($null, @($file, $url))
    $zone = Get-Content -LiteralPath $file -Stream Zone.Identifier
    if ('ZoneId=3' -notin $zone -or "HostUrl=$url" -notin $zone -or [IO.File]::ReadAllText($file) -ne 'fixture') {
        throw 'The launcher failed to preserve the file and its Internet zone.'
    }
} finally { Remove-Item -LiteralPath $file -Force }
