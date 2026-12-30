{ 安装器有管理员权限，而数据目录归用户：里面要是有指向别处的目录联接或符号链接，
  跟着它写、搬或删，动的就是外面的文件。tests/uninstall-keep-data.ps1 把这个文件原样编进探针真跑。}
function GetFileAttributesW(lpFileName: String): DWORD;
  external 'GetFileAttributesW@kernel32.dll stdcall';

function IsLink(const Path: String): Boolean;
var
  Attributes: DWORD;
begin
  Attributes := GetFileAttributesW(Path);
  Result := (Attributes <> $FFFFFFFF) and ((Attributes and FILE_ATTRIBUTE_REPARSE_POINT) <> 0);
end;

{ Path 本身或它下面的第一个链接；没有就返回空串。遇到链接就停，不进去看。}
function FirstLinkIn(const Path: String): String;
var
  FindRec: TFindRec;
begin
  Result := '';
  if IsLink(Path) then
  begin
    Result := Path;
    exit;
  end;
  if not FindFirst(AddBackslash(Path) + '*', FindRec) then
    exit;
  try
    repeat
      if (FindRec.Name <> '.') and (FindRec.Name <> '..') then
      begin
        if (FindRec.Attributes and FILE_ATTRIBUTE_REPARSE_POINT) <> 0 then
          Result := AddBackslash(Path) + FindRec.Name
        else if (FindRec.Attributes and FILE_ATTRIBUTE_DIRECTORY) <> 0 then
          Result := FirstLinkIn(AddBackslash(Path) + FindRec.Name);
      end;
    until (Result <> '') or (not FindNext(FindRec));
  finally
    FindClose(FindRec);
  end;
end;
