param([Parameter(Mandatory=$true)][string]$Launcher)
$ErrorActionPreference = 'Stop'
# Run using Windows PowerShell (.NET Framework), the runtime of the shipped launcher.
$assembly = [Reflection.Assembly]::LoadFrom((Resolve-Path -LiteralPath $Launcher).Path)
$updater = $assembly.GetType('Atualizacao')
$flags = [Reflection.BindingFlags]'NonPublic,Static'
$method = $updater.GetMethod('MarcarOrigemInternet', $flags)
$window = [IntPtr]1
$command = $updater.GetMethod('Comando', $flags).Invoke($null, @(
    'C:\Update Cache\Setup.exe', 'C:\Games\Bleach', 'C:\Player Data', 'en', $window))
if (!$command.UseShellExecute -or !$command.ErrorDialog -or $command.ErrorDialogParentHandle -ne $window) {
    throw 'The launcher must allow the Windows shell to display dialogs owned by its window.'
}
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
