#include "tests/includes/test_framework.h"
#include "tests/includes/test_utf8_path.h"

#include "utils/common_utils.h"

#include <windows.h>

#include <aclapi.h>
#include <sddl.h>

#include <filesystem>
#include <fstream>
#include <string>
#include <system_error>

namespace
{
namespace fs = std::filesystem;

constexpr wchar_t kUsersSid[] = L"S-1-5-32-545";
constexpr wchar_t kGuestsSid[] = L"S-1-5-32-546";

class TempTree
{
  public:
    explicit TempTree(const wchar_t *name)
        : path_(test::TempRoot() / (L"msime-access-" + std::to_wstring(GetCurrentProcessId())) / L"用户 目录" / name)
    {
        std::error_code ignored;
        fs::remove_all(path_, ignored);
        fs::create_directories(path_);
        // 临时目录自己可能就对所有用户开放，先断开继承，断言才只反映被测代码。
        PSECURITY_DESCRIPTOR descriptor = nullptr;
        REQUIRE(ConvertStringSecurityDescriptorToSecurityDescriptorW(
            L"D:P(A;OICI;FA;;;SY)(A;OICI;FA;;;BA)(A;OICI;FA;;;OW)", SDDL_REVISION_1, &descriptor, nullptr));
        const BOOL applied = SetFileSecurityW(path_.c_str(), DACL_SECURITY_INFORMATION, descriptor);
        LocalFree(descriptor);
        REQUIRE(applied);
    }

    ~TempTree()
    {
        std::error_code ignored;
        fs::remove_all(path_, ignored);
        fs::remove(path_.parent_path(), ignored);
        fs::remove(path_.parent_path().parent_path(), ignored);
    }

    const fs::path &path() const
    {
        return path_;
    }

  private:
    fs::path path_;
};

void WriteFileAt(const fs::path &path)
{
    std::ofstream(path) << "text";
}

void Grant(const fs::path &path, const wchar_t *sid_text, bool inheritable)
{
    PSID sid = nullptr;
    REQUIRE(ConvertStringSidToSidW(sid_text, &sid));
    EXPLICIT_ACCESSW access{};
    access.grfAccessPermissions = GENERIC_ALL;
    access.grfAccessMode = GRANT_ACCESS;
    access.grfInheritance = inheritable ? SUB_CONTAINERS_AND_OBJECTS_INHERIT : NO_INHERITANCE;
    access.Trustee.TrusteeForm = TRUSTEE_IS_SID;
    access.Trustee.ptstrName = static_cast<LPWSTR>(sid);
    std::wstring name = path.wstring();
    PACL old_dacl = nullptr;
    PACL new_dacl = nullptr;
    PSECURITY_DESCRIPTOR descriptor = nullptr;
    REQUIRE(GetNamedSecurityInfoW(name.c_str(), SE_FILE_OBJECT, DACL_SECURITY_INFORMATION, nullptr, nullptr, &old_dacl,
                                  nullptr, &descriptor) == ERROR_SUCCESS);
    REQUIRE(SetEntriesInAclW(1, &access, old_dacl, &new_dacl) == ERROR_SUCCESS);
    REQUIRE(SetNamedSecurityInfoW(name.data(), SE_FILE_OBJECT, DACL_SECURITY_INFORMATION, nullptr, nullptr, new_dacl,
                                  nullptr) == ERROR_SUCCESS);
    LocalFree(new_dacl);
    LocalFree(descriptor);
    LocalFree(sid);
}

bool HasAccess(const fs::path &path, const wchar_t *sid_text)
{
    PSID sid = nullptr;
    REQUIRE(ConvertStringSidToSidW(sid_text, &sid));
    PACL dacl = nullptr;
    PSECURITY_DESCRIPTOR descriptor = nullptr;
    REQUIRE(GetNamedSecurityInfoW(path.c_str(), SE_FILE_OBJECT, DACL_SECURITY_INFORMATION, nullptr, nullptr, &dacl,
                                  nullptr, &descriptor) == ERROR_SUCCESS);
    bool found = false;
    for (DWORD index = 0; dacl && index < dacl->AceCount; ++index)
    {
        void *raw = nullptr;
        if (GetAce(dacl, index, &raw) && static_cast<ACE_HEADER *>(raw)->AceType == ACCESS_ALLOWED_ACE_TYPE &&
            EqualSid(&static_cast<ACCESS_ALLOWED_ACE *>(raw)->SidStart, sid))
            found = true;
    }
    LocalFree(descriptor);
    LocalFree(sid);
    return found;
}
} // namespace

TEST_CASE(opening_the_data_directory_does_not_share_it_with_other_accounts)
{
    const TempTree tree(L"open");
    WriteFileAt(tree.path() / L"config.toml");
    REQUIRE(!HasAccess(tree.path(), kUsersSid));
    SetEnvironmentVariableW(L"METASEQUOIA_IME_CONFIG_DIR", tree.path().c_str());
    CommonUtils::ensure_ime_data_writable();
    SetEnvironmentVariableW(L"METASEQUOIA_IME_CONFIG_DIR", nullptr);
    REQUIRE(!HasAccess(tree.path(), kUsersSid));
    REQUIRE(!HasAccess(tree.path() / L"config.toml", kUsersSid));
    std::ofstream writable(tree.path() / L"config.toml", std::ios::app);
    REQUIRE(writable.good());
}

TEST_CASE(old_grants_to_all_users_are_removed_below_the_data_directory)
{
    const TempTree tree(L"clean");
    fs::create_directories(tree.path() / L"skins" / L"mine");
    const fs::path config = tree.path() / L"config.toml";
    const fs::path nested = tree.path() / L"skins" / L"mine" / L"skin.toml";
    WriteFileAt(config);
    WriteFileAt(nested);
    Grant(config, kUsersSid, false);
    Grant(config, kGuestsSid, false);
    Grant(tree.path() / L"skins", kUsersSid, true);
    REQUIRE(HasAccess(nested, kUsersSid));

    REQUIRE(CommonUtils::remove_users_access_below(tree.path().wstring()));

    REQUIRE(!HasAccess(config, kUsersSid));
    REQUIRE(!HasAccess(tree.path() / L"skins", kUsersSid));
    REQUIRE(!HasAccess(nested, kUsersSid));
    // 用户自己加的其他授权不动。
    REQUIRE(HasAccess(config, kGuestsSid));
}

TEST_CASE(a_data_directory_still_shared_on_purpose_is_left_alone)
{
    const TempTree tree(L"shared");
    const fs::path config = tree.path() / L"config.toml";
    WriteFileAt(config);
    Grant(config, kUsersSid, false);
    Grant(tree.path(), kUsersSid, true);
    REQUIRE(CommonUtils::remove_users_access_below(tree.path().wstring()));
    REQUIRE(HasAccess(config, kUsersSid));
}

TEST_CASE(cleaning_the_data_directory_does_not_follow_junctions)
{
    const TempTree outside(L"outside");
    const TempTree tree(L"junction");
    const fs::path victim = outside.path() / L"victim.txt";
    WriteFileAt(victim);
    Grant(victim, kUsersSid, false);
    const fs::path link = tree.path() / L"models";
    const std::wstring command =
        L"cmd.exe /d /c mklink /J \"" + link.wstring() + L"\" \"" + outside.path().wstring() + L"\" >nul";
    std::wstring mutable_command = command;
    STARTUPINFOW startup{sizeof(startup)};
    PROCESS_INFORMATION process{};
    REQUIRE(CreateProcessW(nullptr, mutable_command.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr,
                           &startup, &process));
    WaitForSingleObject(process.hProcess, 30000);
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
    REQUIRE(fs::exists(link / L"victim.txt"));

    const bool clean = CommonUtils::remove_users_access_below(tree.path().wstring());
    const bool kept = HasAccess(victim, kUsersSid);
    // 先摘掉联接本身，再让 TempTree 清理。
    RemoveDirectoryW(link.c_str());
    REQUIRE(clean);
    REQUIRE(kept);
}
