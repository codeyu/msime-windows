{ 数据目录只给安装它的账户用：里面有用户词库、配置和（开启后的）剪贴板历史，同一台电脑上的其他账户不该读写。
  tests/data-dir-access.ps1 把这个文件原样编进探针真跑。}
function GetCurrentProcessId: DWORD;
  external 'GetCurrentProcessId@kernel32.dll stdcall';
function ProcessIdToSessionId(ProcessId: DWORD; var SessionId: DWORD): BOOL;
  external 'ProcessIdToSessionId@kernel32.dll stdcall';

{ 发起安装的登录用户。安装程序提权后可能是另一个管理员账户，不能拿自己的身份代替。
  没有登录会话时（SYSTEM 或远程批量部署）返回空串。}
function InstallingUserSid: String;
var
  SessionId: DWORD;
  Sid: String;
begin
  Result := '';
  if not ProcessIdToSessionId(GetCurrentProcessId, SessionId) then
    exit;
  Sid := '';
  if not RegQueryStringValue(
    HKLM64,
    'SOFTWARE\Microsoft\Windows\CurrentVersion\Authentication\LogonUI\SessionData\' + IntToStr(SessionId),
    'LoggedOnUserSID',
    Sid
  ) then
    exit;
  Sid := Trim(Sid);
  { 本机或域账户，或者 Entra ID 账户；内置账户和组一概不认。}
  if (Pos('S-1-5-21-', Sid) = 1) or (Pos('S-1-12-1-', Sid) = 1) then
    Result := Sid;
end;

function RunIcacls(const Directory, Arguments: String): Boolean;
var
  ResultCode: Integer;
begin
  ResultCode := -1;
  Result :=
    Exec(
      ExpandConstant('{sys}\icacls.exe'),
      '"' + Directory + '" ' + Arguments + ' /Q',
      '',
      SW_HIDE,
      ewWaitUntilTerminated,
      ResultCode
    ) and (ResultCode = 0);
  if not Result then
    Log('icacls ' + Arguments + ' failed with exit code ' + IntToStr(ResultCode) + ': ' + Directory);
end;

{ 返回 True 表示目录已经收紧到 Sid 这一个账户（和系统、管理员）。
  这里只改目录本身，子项靠继承跟上，绝不能加 /T：icacls 会跟着目录联接走，用户能在这个目录里放联接，
  提权的安装程序就会改到外面去。子项上旧版留下的授权由 RemoveSharedAccessAsUser 以用户身份去掉。}
function RestrictDataDir(const Directory, Sid: String; Exclusive: Boolean): Boolean;
begin
  Result := False;
  if Sid = '' then
  begin
    { 不知道是谁在用，收紧了可能谁都打不了字，沿用共享授权。}
    Log('No interactive user found; the data directory stays writable for all users.');
    RunIcacls(Directory, '/grant *S-1-5-32-545:(OI)(CI)M');
    exit;
  end;
  if not Exclusive then
  begin
    { 旧版可能把数据装进了用户自己的文件夹（#537）。断开继承会把别人挡在用户自己的文件外面，只保证本人能用。}
    Log('The data directory also holds other files; its inherited permissions are left alone.');
    RunIcacls(Directory, '/grant *' + Sid + ':(OI)(CI)F');
    exit;
  end;
  { 先确保本人、系统和管理员都有权限，再断开继承；这一步失败就不往下收。
    别的账户自己运行过安装程序的，它那条授权会留着。}
  if not RunIcacls(
    Directory,
    '/grant:r *S-1-5-18:(OI)(CI)F *S-1-5-32-544:(OI)(CI)F *' + Sid + ':(OI)(CI)F'
  ) then
    exit;
  if not RunIcacls(Directory, '/inheritance:r') then
    exit;
  Result := RunIcacls(Directory, '/remove:g *S-1-5-32-545 *S-1-5-11 *S-1-1-0');
end;
