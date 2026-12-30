{ 可选词库页，只编进完整包。每次安装都显示：覆盖安装会重新生成词库，用户可以借机补装或去掉五笔。
  默认沿用上次的选择（注册表 WubiDictionary），第一次安装默认勾选。静默安装用 /WUBI=0 或 /WUBI=1 指定。}
function WubiSelectedByDefault: Boolean;
var
  Choice: String;
begin
  Choice := Trim(ExpandConstant('{param:WUBI|}'));
  if Choice = '' then
    RegQueryStringValue(HKLM, 'Software\Metasequoia\MetasequoiaIME', 'WubiDictionary', Choice);
  Result := Choice <> '0';
end;

procedure CreateDictionaryPage(AfterID: Integer);
begin
  DictionaryPage := CreateInputOptionPage(
    AfterID, '可选词库', '选择要安装的词库',
    '拼音、英文和日语词库总会安装。不使用五笔可以取消勾选，能省下磁盘空间，也能缩短安装时间。' + #13#10#13#10 +
    '以后想用时重新运行安装包并勾选即可，自造词和设置都会保留。',
    False, False);
  WubiIndex := DictionaryPage.Add('安装五笔词库（86、98、新世纪）');
  DictionaryPage.Values[WubiIndex] := WubiSelectedByDefault;
end;

{ [Files] 的 Check：没勾选就不解出 msime-wubi.dump，词库生成程序据此不建五笔表。}
function WubiSelected: Boolean;
begin
  Result := DictionaryPage.Values[WubiIndex];
end;

function WubiRegistryValue(Param: String): String;
begin
  if WubiSelected then
    Result := '1'
  else
    Result := '0';
end;

{ 用户现有配置里的输入方案是不是五笔。换数据目录时配置还没搬过去，所以两处都看。}
function ConfiguredSchemeIsWubi: Boolean;
var
  Lines: TArrayOfString;
  Index: Integer;
  Line: String;
  InInput: Boolean;
begin
  Result := False;
  if (not LoadStringsFromFile(UserConfigPath, Lines)) and
     (not LoadStringsFromFile(AddBackslash(ResolvePreviousDataDir) + 'config.toml', Lines)) then
    Exit;
  InInput := False;
  for Index := 0 to GetArrayLength(Lines) - 1 do
  begin
    Line := Trim(Lines[Index]);
    if (Length(Line) > 0) and (Line[1] = '[') then
      InInput := Pos('[input]', Line) = 1
    else if InInput then
    begin
      StringChangeEx(Line, ' ', '', True);
      if (Pos('schema="wubi"', Line) = 1) or (Pos('schema=''wubi''', Line) = 1) then
      begin
        Result := True;
        Exit;
      end;
    end;
  end;
end;

{ 正在用五笔的人去掉五笔词库，装完就打不出字，先确认。}
function ConfirmDictionaryChoice: Boolean;
begin
  Result := True;
  if WizardSilent or WubiSelected or (not ConfiguredSchemeIsWubi) then
    Exit;
  Result := MsgBox(
    '你现在的输入方案是五笔。不安装五笔词库，装完后要先在设置里换成全拼或双拼才能打字。' + #13#10 + #13#10 +
    '确定不安装五笔词库吗？',
    mbConfirmation, MB_YESNO or MB_DEFBUTTON2) = IDYES;
end;
