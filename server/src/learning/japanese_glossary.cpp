#include "learning/japanese_glossary.h"

#include "utils/common_utils.h"

#include <Windows.h>

#include <algorithm>
#include <array>
#include <climits>
#include <cstdint>
#include <cstring>
#include <memory>
#include <optional>
#include <vector>

namespace learning
{
namespace
{
#pragma pack(push, 1)
struct ModelHeader
{
    char magic[8];
    std::uint32_t version;
    std::uint32_t token_count;
    std::uint32_t connection_size;
    std::uint32_t reserved;
    std::uint64_t token_offset;
    std::uint64_t connection_offset;
    std::uint64_t string_offset;
    std::uint64_t string_size;
};

struct ModelToken
{
    std::uint32_t reading_offset;
    std::uint16_t reading_length;
    std::uint32_t surface_offset;
    std::uint16_t surface_length;
    std::uint16_t left_id;
    std::uint16_t right_id;
    std::int32_t word_cost;
};
#pragma pack(pop)
static_assert(sizeof(ModelHeader) == 56);
static_assert(sizeof(ModelToken) == 20);

constexpr char kMagic[8] = {'M', 'S', 'J', 'P', 'D', 'T', '1', '\0'};

constexpr wchar_t kFirstHan = L'\u4E00';
constexpr wchar_t kLastHan = L'\u9FFF';
constexpr wchar_t kRepeatMark = L'々';
constexpr std::size_t kHanCount = kLastHan - kFirstHan + 1;
constexpr std::size_t kMaxSpellings = 8;

// 日语汉字 -> 简体字，两个字一组。系统的繁简转换只认旧字形，这里补新字体和日语独有的写法；同一个日语字
// 对应几个简体字时写几组（弁 对应 辩、便、辨、瓣），日语词按每种写法各收一条。
constexpr wchar_t kJapaneseToSimplified[] =
    L"駅驿駅站沢泽戸户瀬濑塚冢広广実实徳德関关県县黒黑発发豊丰蔵藏郷乡恵惠気气栄荣産产戦战満满楽乐稲稻"
    L"辺边経经鉄铁塩盐滝泷総总嶋岛竜龙観观穂穗桜樱薬药児儿団团亀龟円圆円元亜亚対对増增権权転转絵绘曽曾"
    L"売卖変变検检伝传脇胁両两毎每寛宽図图応应査查帯带巻卷済济価价営营姫姬専专啓启験验収收渕渊冨富値值"
    L"眞真乗乘仏佛焼烧軽轻歩步歳岁撃击説说労劳録录荘庄様样頼赖続续斎斋覚觉険险悪恶霊灵緑绿舘馆剤剂縄绳"
    L"圧压処处単单効效舎舍鎌镰剣剑継继氷冰峯峰浄净斉齐雑杂歯齿仮假顕显弾弹顔颜歴历庁厅帰归呉吴読读絶绝"
    L"闘斗聡聪巣巢渋涩昇升縁缘抜拔惣总働动渓溪暁晓厳严銭钱薗园聴听脳脑埜野鉢钵廃废隠隐鉱矿従从挙举拝拜"
    L"瑠琉廻回覧览圏圈髪发訳译苅刈獣兽囲围釈释覇霸薫熏舗铺衆众鶏鸡齢龄譲让払拂晩晚嵜崎姉姐姉姊兎兔髙高"
    L"拡扩駄驮掲揭窓窗篭笼畳叠菓果縦纵摂摄択择壱壹壊坏渉涉隣邻讃赞舩船遅迟嶌岛麺面鋭锐拠据酔醉懐怀邉边"
    L"勧劝勲勋徴征塁垒礒矶暦历巌岩蛍萤歓欢闇暗粧妆奨奖騨騨騨驒駆驱賛赞臓脏栢柏猟猎呑吞黙默汚污勅敕髄髓"
    L"鋳铸邨村繊纤竪竖捜搜壷壶錬炼殻壳鰐鳄閲阅嚢囊涙泪竈灶竃灶騒骚寳宝濵滨栁柳戯戏艶艳粛肃砕碎醸酿靭韧"
    L"靱韧盃杯呪咒醤酱穏稳桟栈粋粹剰剩頬颊鍼针繋系頚颈碁棋剱剑逓递壌壤謡谣鴎鸥爲为蝋蜡尭尧穣穰挿插隷隶"
    L"焔焰屍尸戻戾弐贰蹟迹箒帚愼慎嬢娘椀碗慾欲萠萌楕椭喩喻賎贱繍绣渇渴陥陷躰体犠牺曵曳娯娱菫堇糺纠悩恼"
    L"揺摇倹俭遡溯蝿蝇暎映鹸碱痩瘦撹搅崑昆塲场唖哑輌辆蒐搜莵兔涜渎溌泼塡填顚颠簒篡煖暖竝并徃往衞卫鼡鼠"
    L"莚筵慙惭鴬莺頴颖穐秋梱捆籏旗鈎钩鎭镇鐡铁逹达澁涩皷鼓諌谏鴈雁贋赝飜翻兪俞悳德纒缠晧皓旛幡煕熙皐皋"
    L"楳梅栃栃栃枥浜滨芸艺弁辩弁便弁辨弁瓣弁弁欠缺欠欠予预予予缶罐糸糸糸丝連连連联撮摄撮撮搾榨絋纮瀞静"
    L"瀞瀞乾干乾乾餠饼鍊炼壜坛隲骘靑青綠绿卽即渚渚後后疎疏癒愈倶俱";
static_assert((std::size(kJapaneseToSimplified) - 1) % 2 == 0);

// 单字的读音在词典里分散在接尾、量词等词性上，按成本挑出来的常常不是单独用时的读音，常用的在这里写定。
struct FixedGloss
{
    const char *simplified;
    const char *gloss;
};
constexpr FixedGloss kFixed[] = {
    {"上", "上; うえ"},   {"下", "下; した"},   {"中", "中; なか"}, {"日", "日; ひ"},     {"头", "頭; あたま"},
    {"鱼", "魚; さかな"}, {"米", "米; こめ"},   {"骨", "骨; ほね"}, {"外", "外; そと"},   {"内", "内; うち"},
    {"牛", "牛; うし"},   {"林", "林; はやし"}, {"田", "田; た"},   {"佛", "仏; ほとけ"},
};

// 这些中文常用词在日语里只作地名或姓氏，标出来会让人以为是同一个词。
constexpr const char *kSkipped[] = {"马上", "日出", "产品", "吉利", "饭馆", "首部", "天花", "分部", "直入",
                                    "取出", "有毛", "平手", "天生", "石子", "梨子", "久远", "一针"};

// 词典里的词性编号，随 product-lock.json 固定的那一版词典而定。
constexpr int kNounFirst = 1841;
constexpr int kNounLast = 1948;
constexpr int kPersonName = 1921;
constexpr int kGivenName = 1922;
constexpr int kSurname = 1923;
constexpr int kProperFirst = 1920;
constexpr int kPlace = 1924;
constexpr int kRegion = 1927;
constexpr int kCountry = 1928;

// 越小越常用，nullopt 是不收。生僻词不收：「朋友」「明天」这类中文常用词在日语里是极少见的词，标出来会误导。
std::optional<int> Rank(int pos, int cost, bool single)
{
    const bool noun = pos >= kNounFirst && pos <= kNounLast;
    if (single)
        return noun && (pos < kProperFirst || pos > kPlace) && cost <= 5000 ? std::optional<int>(cost) : std::nullopt;
    if (pos == kGivenName || pos == kPersonName)
        return std::nullopt;
    if (pos == kSurname)
        cost += 1000;
    else if (!noun)
        cost += 2000;
    const bool name = pos == kSurname || pos == kPlace || pos == kRegion || pos == kCountry;
    return cost <= (name ? 5800 : 5400) ? std::optional<int>(cost) : std::nullopt;
}

bool IsHan(wchar_t ch)
{
    return ch >= kFirstHan && ch <= kLastHan;
}

class Simplifier
{
  public:
    Simplifier()
    {
        std::wstring all(kHanCount, L'\0');
        for (std::size_t i = 0; i < kHanCount; ++i)
            all[i] = static_cast<wchar_t>(kFirstHan + i);
        std::wstring simplified(kHanCount, L'\0');
        const int length = static_cast<int>(kHanCount);
        if (LCMapStringEx(L"zh-CN", LCMAP_SIMPLIFIED_CHINESE, all.data(), length, simplified.data(), length, nullptr,
                          nullptr, 0) != length)
            simplified = std::move(all);
        for (std::size_t i = 0; i < kHanCount; ++i)
            spellings_[i] = std::wstring(1, simplified[i]);
        std::vector<bool> listed(kHanCount);
        for (std::size_t i = 0; i + 1 < std::size(kJapaneseToSimplified); i += 2)
        {
            const std::size_t slot = kJapaneseToSimplified[i] - kFirstHan;
            if (!listed[slot])
                spellings_[slot].clear();
            listed[slot] = true;
            spellings_[slot] += kJapaneseToSimplified[i + 1];
        }
    }

    std::vector<std::wstring> Spellings(const std::wstring &surface) const
    {
        std::vector<std::wstring> results(1);
        for (const wchar_t ch : surface)
        {
            if (ch == kRepeatMark)
            {
                for (std::wstring &text : results)
                    text += text.back();
                continue;
            }
            const std::wstring &choices = spellings_[ch - kFirstHan];
            std::vector<std::wstring> next;
            for (const std::wstring &text : results)
            {
                for (const wchar_t choice : choices)
                {
                    if (next.size() < kMaxSpellings)
                        next.push_back(text + choice);
                }
            }
            results = std::move(next);
        }
        return results;
    }

  private:
    std::array<std::wstring, kHanCount> spellings_;
};

struct HandleCloser
{
    void operator()(HANDLE handle) const
    {
        CloseHandle(handle);
    }
};
using UniqueHandle = std::unique_ptr<void, HandleCloser>;
struct ViewCloser
{
    void operator()(const char *view) const
    {
        UnmapViewOfFile(view);
    }
};
} // namespace

bool JapaneseGlossary::Load(const std::wstring &model_path)
{
    entries_.clear();
    const HANDLE opened =
        CreateFileW(model_path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                    OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (opened == INVALID_HANDLE_VALUE)
        return false;
    const UniqueHandle file(opened);
    LARGE_INTEGER size{};
    if (!GetFileSizeEx(file.get(), &size) || size.QuadPart < static_cast<LONGLONG>(sizeof(ModelHeader)))
        return false;
    const UniqueHandle mapping(CreateFileMappingW(file.get(), nullptr, PAGE_READONLY, 0, 0, nullptr));
    if (!mapping)
        return false;
    const std::unique_ptr<const char, ViewCloser> view(
        static_cast<const char *>(MapViewOfFile(mapping.get(), FILE_MAP_READ, 0, 0, 0)));
    return view && Read(view.get(), static_cast<std::size_t>(size.QuadPart));
}

bool JapaneseGlossary::Read(const char *data, std::size_t size)
{
    ModelHeader header{};
    std::memcpy(&header, data, sizeof(header));
    if (std::memcmp(header.magic, kMagic, sizeof(kMagic)) != 0 || header.version != 1 || header.token_offset > size ||
        header.token_count > (size - header.token_offset) / sizeof(ModelToken) || header.string_offset > size ||
        header.string_size > size - header.string_offset)
        return false;

    const auto simplifier = std::make_unique<Simplifier>();
    const char *tokens = data + header.token_offset;
    const char *strings = data + header.string_offset;
    std::wstring surface;
    for (std::uint32_t i = 0; i < header.token_count; ++i)
    {
        ModelToken token;
        std::memcpy(&token, tokens + static_cast<std::size_t>(i) * sizeof(ModelToken), sizeof(token));
        // 一个汉字三个字节，先按长度和成本排掉绝大多数词，再转码。
        if (token.surface_length == 0 || token.surface_length % 3 != 0)
            continue;
        const std::optional<int> rank = Rank(token.left_id, token.word_cost, token.surface_length == 3);
        if (!rank)
            continue;
        if (std::uint64_t{token.surface_offset} + token.surface_length > header.string_size ||
            std::uint64_t{token.reading_offset} + token.reading_length > header.string_size)
        {
            entries_.clear();
            return false;
        }
        const std::string text(strings + token.surface_offset, token.surface_length);
        surface = string_to_wstring(text);
        if (surface.empty() || !IsHan(surface.front()) ||
            !std::all_of(surface.begin(), surface.end(), [](wchar_t ch) { return IsHan(ch) || ch == kRepeatMark; }))
            continue;
        for (const std::wstring &spelling : simplifier->Spellings(surface))
        {
            Entry &entry = entries_[wstring_to_string(spelling)];
            if (!entry.gloss.empty() && entry.cost <= *rank)
                continue;
            entry.cost = *rank;
            entry.gloss = text + "; " + std::string(strings + token.reading_offset, token.reading_length);
        }
    }
    for (const char *word : kSkipped)
        entries_.erase(word);
    for (const FixedGloss &fixed : kFixed)
        entries_[fixed.simplified] = {INT_MIN, fixed.gloss};
    return true;
}

std::string JapaneseGlossary::Find(std::string_view simplified) const
{
    const auto found = entries_.find(std::string(simplified));
    return found == entries_.end() ? std::string{} : found->second.gloss;
}
} // namespace learning
