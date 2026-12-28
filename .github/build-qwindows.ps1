# Builds only Qt's Windows platform plugin (qwindows.dll) from this source tree, against the
# prebuilt Qt that the Krita developers publish. The GitHub workflow runs this script, and it
# runs the same way on any Windows PC with Git, Python 3.13 and llvm-mingw.
#
#   build-qwindows.ps1 -Step deps  -WorkDir C:\w -LlvmMingw C:\llvm-mingw -Python C:\python\python.exe
#   build-qwindows.ps1 -Step build -WorkDir C:\w -LlvmMingw C:\llvm-mingw
param(
    [Parameter(Mandatory)][ValidateSet('deps', 'build')][string]$Step,
    [Parameter(Mandatory)][string]$WorkDir,
    [Parameter(Mandatory)][string]$LlvmMingw,
    [string]$Python = 'python',
    [int]$Jobs = [Environment]::ProcessorCount
)
$ErrorActionPreference = 'Stop'

# Scripts that fetch the prebuilt libraries. The libraries themselves are not pinned: KDE
# only serves the latest ones.
$depsRepos = @(
    @{ Path = 'krita-deps-management'; Url = 'https://invent.kde.org/packaging/krita-deps-management.git'; Commit = '3e9eb8a143c114aa33520421a67c8edfeef649ee' },
    @{ Path = 'krita-deps-management\ci-utilities'; Url = 'https://invent.kde.org/packaging/krita-ci-utilities.git'; Commit = 'b591f0ef834d061329707e8841b97ff6a0b3c48b' }
)

$source = Split-Path $PSScriptRoot
# Prefer Git's cmd folder: its other folders also contain sh.exe and libraries.
$gitDirs = @(Get-Command git.exe -All | ForEach-Object { Split-Path $_.Source })
$git = @(@($gitDirs -like '*\cmd') + $gitDirs)[0]
$Python = (Get-Command $Python).Source
$LlvmMingw = (Resolve-Path $LlvmMingw).Path
[void](New-Item -ItemType Directory -Force $WorkDir)
$WorkDir = (Resolve-Path $WorkDir).Path
Set-Location $WorkDir

# Other compilers and Pythons on PATH break the build, so start from a minimal PATH.
$env:PATH = "$env:SystemRoot\System32;$env:SystemRoot;$env:SystemRoot\System32\Wbem;$env:SystemRoot\System32\WindowsPowerShell\v1.0;$git"
$env:PYTHONUTF8 = '1'
Remove-Item Env:PYTHONHOME, Env:PYTHONPATH -ErrorAction SilentlyContinue

function Invoke-Native([string]$Exe, [string[]]$Arguments) {
    & $Exe @Arguments
    if ($LASTEXITCODE -ne 0) { throw "$Exe failed with exit code $LASTEXITCODE" }
}
function Invoke-Cmd([string]$Command) {
    & cmd.exe /d /s /c "$Command"
    if ($LASTEXITCODE -ne 0) { throw "failed with exit code ${LASTEXITCODE}: $Command" }
}

if ($Step -eq 'deps') {
    foreach ($repo in $depsRepos) {
        Invoke-Native git @('init', '-q', $repo.Path)
        Invoke-Native git @('-C', $repo.Path, 'fetch', '-q', '--depth', '1', $repo.Url, $repo.Commit)
        Invoke-Native git @('-C', $repo.Path, 'checkout', '-q', '--force', 'FETCH_HEAD')
    }
    Invoke-Native $Python @('-m', 'venv', 'PythonEnv')
    $venvPython = "$WorkDir\PythonEnv\Scripts\python.exe"
    Invoke-Native $venvPython @('-m', 'pip', 'install', '-q', '--disable-pip-version-check', '-r', 'krita-deps-management\requirements.txt')
    Invoke-Native $venvPython @('-m', 'pip', 'install', '-q', '--disable-pip-version-check', '-r', 'krita-deps-management\ci-utilities\requirements-windows.txt')
    Invoke-Native $venvPython @('krita-deps-management\tools\setup-env.py', '-v', 'PythonEnv',
        '-p', "$LlvmMingw\bin", '-p', "$LlvmMingw\x86_64-w64-mingw32\bin")
    # Only Qt and the libraries it needs, not everything that Krita needs.
    @('Dependencies:', "- 'on':", "  - '@all'", '  require:', '    base/qt: master') | Set-Content '.kde-ci.yml' -Encoding ascii
    Invoke-Cmd "call `"$WorkDir\base-env.bat`" && set KDECI_GLOBAL_CONFIG_OVERRIDE_PATH=&& python -s krita-deps-management\ci-utilities\run-ci-build.py --only-env -e env --project krita --branch master --platform Windows"
    if (-not (Test-Path '_install\bin\qmake.exe')) { throw 'The prebuilt Qt was not installed.' }
}
else {
    $build = "$WorkDir\build"
    $dist = "$WorkDir\dist"
    foreach ($dir in $build, $dist) {
        if (Test-Path $dir) { Remove-Item $dir -Recurse -Force }
        [void](New-Item -ItemType Directory $dir)
    }
    # qmake looks for .qmake.conf by going up from the project and the build folder in step, so
    # the build folder must be as deep as the project is in the source tree.
    $build = "$build\src\plugins\platforms\windows"
    [void](New-Item -ItemType Directory $build)
    $project = "$source\src\plugins\platforms\windows\windows.pro"
    # Without DESTDIR, Qt's build rules would put the plugin in \plugins of the current drive.
    $destDir = $dist -replace '\\', '/'
    Invoke-Cmd "call `"$WorkDir\env.bat`" && cd /d `"$build`" && `"$WorkDir\_install\bin\qmake.exe`" -spec win32-clang-g++ CONFIG+=release `"$project`" -after `"DESTDIR=$destDir`" && mingw32-make -j$Jobs"
    Invoke-Native "$LlvmMingw\bin\llvm-strip.exe" @('--strip-debug', "$dist\qwindows.dll")
    Get-ChildItem $dist | Where-Object Name -ne 'qwindows.dll' | Remove-Item -Force
    Get-FileHash "$dist\qwindows.dll" -Algorithm SHA256 | Format-List Path, Hash
}
