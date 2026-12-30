# 数据目录只给安装它的账户：把生产的 data_dir_access.iss 原样编进探针安装器静默真跑，核对目录和子项最后的权限。
param([string]$Iscc = '')
$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest

function Resolve-Iscc {
    if ($Iscc) { return $Iscc }
    $command = Get-Command 'ISCC.exe' -CommandType Application -ErrorAction SilentlyContinue | Select-Object -First 1
    if ($command) { return $command.Source }
    foreach ($version in @(7, 6)) {
        foreach ($root in @(${env:ProgramFiles(x86)}, $env:ProgramFiles, (Join-Path $env:LOCALAPPDATA 'Programs'))) {
            if (-not $root) { continue }
            $candidate = Join-Path $root "Inno Setup $version\ISCC.exe"
            if (Test-Path -LiteralPath $candidate -PathType Leaf) { return $candidate }
        }
    }
    throw '找不到 ISCC.exe'
}

function Get-Sids([string]$Path) {
    $acl = Get-Acl -LiteralPath $Path
    @($acl.GetAccessRules($true, $true, [Security.Principal.SecurityIdentifier]) |
            ForEach-Object { $_.IdentityReference.Value } | Sort-Object -Unique)
}

function Assert-Sids([string]$Name, [string]$Path, [string[]]$Expected) {
    $actual = Get-Sids $Path
    if (Compare-Object @($Expected | Sort-Object -Unique) $actual) { throw "${Name}：$Path 的权限是 $($actual -join ', ')" }
}

$users = 'S-1-5-32-545'
$system = 'S-1-5-18'
$admins = 'S-1-5-32-544'
$me = [Security.Principal.WindowsIdentity]::GetCurrent().User.Value

$setup = [IO.File]::ReadAllText((Join-Path $PSScriptRoot '../msime_setup.iss'))
if ($setup -match 'GetDataDir\}"; *Permissions:') { throw 'msime_setup.iss 又把数据目录开放给了所有用户' }
if ($setup -match "/grant[^\r\n]*/T") { throw '提权的 icacls 不能递归授权，会跟着目录联接改到外面' }
if ($setup -notmatch 'RestrictDataDir\(AppDataPath, InstallingUserSid, OwnsDataDirExclusively\(AppDataPath\)\)') {
    throw 'EnsureImeUserDataDir 没有收紧数据目录'
}
$module = (Resolve-Path (Join-Path $PSScriptRoot '../data_dir_access.iss')).Path

$work = Join-Path ([IO.Path]::GetTempPath()) ('msime-data-access-' + [Guid]::NewGuid().ToString('N'))
try {
    New-Item -ItemType Directory -Force -Path $work | Out-Null
    @"
[Setup]
AppName=Data directory access probe
AppVersion=1.0
CreateAppDir=no
PrivilegesRequired=lowest
Uninstallable=no
OutputDir=$work
OutputBaseFilename=data-access-probe
[Code]
#include "$module"

procedure CurStepChanged(CurStep: TSetupStep);
var
  Sid: String;
  Restricted: Boolean;
begin
  if CurStep <> ssPostInstall then
    Exit;
  Sid := ExpandConstant('{param:SID|}');
  if Sid = 'none' then
    Sid := '';
  Restricted := RestrictDataDir(ExpandConstant('{param:DATA}'), Sid, ExpandConstant('{param:EXCLUSIVE|1}') = '1');
  SaveStringToFile(ExpandConstant('{param:REPORT}'),
    IntToStr(Ord(Restricted)) + #13#10 + InstallingUserSid + #13#10, False);
end;
"@ | Set-Content -LiteralPath (Join-Path $work 'probe.iss') -Encoding utf8BOM
    & (Resolve-Iscc) /Q (Join-Path $work 'probe.iss')
    if ($LASTEXITCODE -ne 0) { throw 'ISCC failed to compile the data directory probe' }

    function Invoke-Case([string]$Name, [string]$Sid, [string]$Exclusive) {
        $parent = Join-Path $work $Name
        $data = Join-Path $parent '用户 数据'
        New-Item -ItemType Directory -Force -Path (Join-Path $data 'skins') | Out-Null
        [IO.File]::WriteAllText((Join-Path $data 'config.toml'), 'x')
        # 上级对所有登录用户开放，相当于装在 D 盘；目录本身再带上旧版安装器给的授权。
        # 临时目录下新建的目录可能自带别的授权，起始权限要整份写死。
        $acl = New-Object Security.AccessControl.DirectorySecurity
        $acl.SetSecurityDescriptorSddlForm("D:P(A;OICI;FA;;;SY)(A;OICI;FA;;;BA)(A;OICI;FA;;;$me)(A;OICI;0x1301bf;;;AU)", 'Access')
        Set-Acl -LiteralPath $parent -AclObject $acl
        & icacls.exe $data /reset /T /Q | Out-Null
        & icacls.exe $data /grant "*${users}:(OI)(CI)M" /Q | Out-Null
        if ($LASTEXITCODE -ne 0) { throw "${Name}：准备权限失败" }
        foreach ($open in $users, 'S-1-5-11') {
            if ((Get-Sids (Join-Path $data 'config.toml')) -notcontains $open) { throw "${Name}：起始权限没有对 $open 开放" }
        }
        $report = Join-Path $parent 'report.txt'
        $process = Start-Process (Join-Path $work 'data-access-probe.exe') -PassThru -ArgumentList @(
            '/VERYSILENT', '/SUPPRESSMSGBOXES', "/DATA=`"$data`"", "/REPORT=`"$report`"", "/SID=$Sid", "/EXCLUSIVE=$Exclusive")
        if (-not $process.WaitForExit(60000)) { $process.Kill($true); throw "${Name}：探针没有结束" }
        if (-not (Test-Path -LiteralPath $report)) { throw "${Name}：探针没有写出结果（退出码 $($process.ExitCode)）" }
        $lines = [IO.File]::ReadAllLines($report)
        [pscustomobject]@{ Data = $data; Restricted = $lines[0] -eq '1'; Detected = $lines[1] }
    }

    $only = @($me, $system, $admins)
    $case = Invoke-Case 'exclusive' $me '1'
    if (-not $case.Restricted) { throw 'exclusive：没有收紧' }
    foreach ($path in @($case.Data, (Join-Path $case.Data 'config.toml'), (Join-Path $case.Data 'skins'))) {
        Assert-Sids 'exclusive' $path $only
    }
    # 有登录会话就必须认出是谁；CI 的服务会话里没有，返回空串，走下面的共享分支。
    if ($case.Detected -and $case.Detected -ne $me) { throw "认出的登录用户不对：$($case.Detected)" }
    if ([Environment]::UserInteractive -and -not $env:CI -and -not $case.Detected) { throw '没有认出登录用户' }

    $case = Invoke-Case 'no-user' 'none' '1'
    if ($case.Restricted -or (Get-Sids $case.Data) -notcontains $users) { throw 'no-user：不知道是谁在用时不该收紧' }

    $case = Invoke-Case 'mixed' $me '0'
    $sids = Get-Sids $case.Data
    if ($case.Restricted -or $sids -notcontains 'S-1-5-11' -or $sids -notcontains $me) { throw 'mixed：混用目录的权限不该断开继承' }

    Write-Host "Data directory access: 3 installs ok, signed-in user detected: $([bool]$case.Detected)"
} finally {
    # 用例失败时目录可能连本人都打不开，先恢复成继承来的权限再删。
    for ($attempt = 1; (Test-Path -LiteralPath $work) -and $attempt -le 10; $attempt++) {
        & icacls.exe $work /reset /T /C /Q 2>&1 | Out-Null
        Remove-Item -LiteralPath $work -Recurse -Force -ErrorAction SilentlyContinue
        if (Test-Path -LiteralPath $work) { Start-Sleep -Milliseconds 300 }
    }
    if (Test-Path -LiteralPath $work) { Write-Warning "临时目录没有删掉：$work" }
}
