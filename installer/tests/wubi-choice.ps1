# 五笔词库可选：把生产的 dictionary_page.iss 和 [Files] 里 dictionary_source 的条目原样编进探针安装器静默真跑，
# 核对没选时不解出 msime-wubi.dump、其余文本源照常解出，并核对「现在用的是不是五笔方案」的判断。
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

$iss = [IO.File]::ReadAllText((Join-Path $PSScriptRoot '../msime_setup.iss')) -replace '\r?\n', "`r`n"
$entries = @([regex]::Matches($iss, '(?m)^Source: "\{#MySourceRoot\}\\dictionary_source\\[^\r\n]*\\\r\n[^\r\n]*') | ForEach-Object { $_.Value })
if ($entries.Count -ne 2) { throw "msime_setup.iss 里 dictionary_source 的条目应有 2 条，找到 $($entries.Count) 条" }
if ($iss -notmatch 'ValueName: "WubiDictionary"; ValueData: "\{code:WubiRegistryValue\}"') {
    throw '安装程序没有记下五笔词库的选择，下次覆盖安装会退回默认值'
}
$page = (Resolve-Path (Join-Path $PSScriptRoot '../dictionary_page.iss')).Path

# 本机装过水杉时，生产脚本会读到真实的上次选择；探针只测命令行与默认值，换成不存在的键。
$pageText = [IO.File]::ReadAllText($page)
$key = 'Software\Metasequoia\MetasequoiaIME'
if (-not $pageText.Contains($key)) { throw 'dictionary_page.iss 不再从原来的注册表键读上次的选择' }

$work = Join-Path ([IO.Path]::GetTempPath()) ('msime-wubi-choice-' + [Guid]::NewGuid().ToString('N'))
try {
    New-Item -ItemType Directory -Force -Path (Join-Path $work 'dictionary_source') | Out-Null
    $common = @('msime.dump', 'english.dump', 'others.dump', 'dict_japanese.tokens', 'dict_japanese.connection')
    foreach ($name in $common + 'msime-wubi.dump') {
        [IO.File]::WriteAllText((Join-Path $work "dictionary_source/$name"), $name)
    }
    $pageText.Replace($key, 'Software\MsimeWubiChoiceProbe\Missing') |
        Set-Content -LiteralPath (Join-Path $work 'page.iss') -Encoding utf8BOM

    @"
#define MySourceRoot "$work"
[Setup]
AppName=Wubi choice probe
AppVersion=1.0
CreateAppDir=no
PrivilegesRequired=lowest
Uninstallable=no
OutputDir=$work
OutputBaseFilename=wubi-choice-probe
WizardStyle=modern dynamic
[Files]
$($entries -join "`r`n")
[Code]
var
  DictionaryPage: TInputOptionWizardPage;
  WubiIndex: Integer;

function ResolvePreviousDataDir: String;
begin
  Result := ExpandConstant('{param:DATA}') + '\previous';
end;

function UserConfigPath: String;
begin
  Result := ExpandConstant('{param:DATA}') + '\config.toml';
end;

#include "page.iss"

procedure InitializeWizard;
begin
  CreateDictionaryPage(wpWelcome);
end;

procedure CurStepChanged(CurStep: TSetupStep);
var
  Found: TFindRec;
  Report: String;
begin
  if CurStep <> ssPostInstall then
    Exit;
  Report := 'registry=' + WubiRegistryValue('') + #13#10;
  if ConfiguredSchemeIsWubi then
    Report := Report + 'scheme=wubi' + #13#10;
  if FindFirst(ExpandConstant('{tmp}\dictionary_source\*'), Found) then
  try
    repeat
      if Found.Attributes and FILE_ATTRIBUTE_DIRECTORY = 0 then
        Report := Report + 'file=' + Found.Name + #13#10;
    until not FindNext(Found);
  finally
    FindClose(Found);
  end;
  SaveStringToFile(ExpandConstant('{param:DATA}') + '\report.txt', Report, False);
end;
"@ | Set-Content -LiteralPath (Join-Path $work 'probe.iss') -Encoding utf8BOM
    & (Resolve-Iscc) /Q (Join-Path $work 'probe.iss')
    if ($LASTEXITCODE -ne 0) { throw 'ISCC failed to compile the Wubi choice probe' }

    $wubiConfig = "[general]`nschema = `"quanpin`"`n[input]`nwubi_schema = `"wubi86`"`nschema = `"wubi`"  # 五笔`n"
    $quanpinConfig = "[input]`nschema = `"quanpin`"`nwubi_schema = `"wubi`"`n[other]`nschema = `"wubi`"`n"
    $cases = @(
        @{ Name = 'default'; Arguments = @(); Wubi = $true; Config = ''; Scheme = $false },
        @{ Name = 'off'; Arguments = @('/WUBI=0'); Wubi = $false; Config = $quanpinConfig; Scheme = $false },
        @{ Name = 'on'; Arguments = @('/WUBI=1'); Wubi = $true; Config = $wubiConfig; Scheme = $true },
        @{ Name = 'previous-dir'; Arguments = @('/WUBI=0'); Wubi = $false; Config = $wubiConfig; Scheme = $true; Previous = $true }
    )
    foreach ($case in $cases) {
        $data = Join-Path $work $case.Name
        New-Item -ItemType Directory -Force -Path (Join-Path $data 'previous') | Out-Null
        if ($case.Config) {
            $config = if ($case.ContainsKey('Previous')) { 'previous/config.toml' } else { 'config.toml' }
            [IO.File]::WriteAllText((Join-Path $data $config), $case.Config)
        }
        $process = Start-Process (Join-Path $work 'wubi-choice-probe.exe') -PassThru -ArgumentList (@(
                '/VERYSILENT', '/SUPPRESSMSGBOXES', "/DATA=`"$data`"") + $case.Arguments)
        if (-not $process.WaitForExit(60000)) { $process.Kill($true); throw "$($case.Name)：探针没有结束" }
        $report = Join-Path $data 'report.txt'
        if (-not (Test-Path -LiteralPath $report)) { throw "$($case.Name)：探针没有写出结果（退出码 $($process.ExitCode)）" }
        $expected = @("registry=$([int]$case.Wubi)")
        if ($case.Scheme) { $expected += 'scheme=wubi' }
        $expected += $common | ForEach-Object { "file=$_" }
        if ($case.Wubi) { $expected += 'file=msime-wubi.dump' }
        $actual = @(Get-Content -LiteralPath $report)
        $difference = Compare-Object ($expected | Sort-Object) ($actual | Sort-Object)
        if ($difference) { throw "$($case.Name)：结果不符：$($actual -join ', ')" }
    }
    Write-Host "Wubi dictionary choice: $($cases.Count) installs ok"
} finally {
    Remove-Item -LiteralPath $work -Recurse -Force -ErrorAction SilentlyContinue
}
