#include <NesoraVoiceFormat.h>
#include "Rules.h"
#include "Defaults.h"
#include <algorithm>
#include <cmath>
#include <fstream>
#include <map>
#include <stdexcept>

const Json& Defaults() {
    static const Json rules = Json::parse(DefaultRules);
    return rules;
}

double Field::Default() const { return Defaults().at(Json::json_pointer(key)).get<double>(); }

double Field::Read(const Json& settings) const {
    const Json::json_pointer path(key);
    return settings.contains(path) ? settings.at(path).get<double>() : Default();
}

void Field::Check(double value) const {
    if (!std::isfinite(value) || value < min || value > max)
        throw std::invalid_argument(key + " の設定範囲は " + Json(min).dump() + " ～ " + Json(max).dump() + " です。");
}

const std::vector<Section>& Sections() {
    static const std::vector<Section> groups = {
        {"音程と語尾", {
            {"/pitch/baseHz", "基準音程", "Hz", 20, 2000, 1, "発話全体の高さの基準です。", 70, 450},
            {"/pitch/highSt", "アクセントの高い音", "半音", -24, 24, .1, "高いモーラの基準音程からの差です。", -6, 12},
            {"/pitch/lowSt", "アクセントの低い音", "半音", -24, 24, .1, "低いモーラの基準音程からの差です。", -12, 6},
            {"/pitch/questionSt", "疑問文の語尾", "半音", -24, 24, .1, "「？」の直前の有声音を上下させます。", -6, 12},
            {"/pitch/statementSt", "平叙文の語尾", "半音", -24, 24, .1, "疑問符のない文の終わりに加える変化です。", -12, 6},
        }},
        {"自然下降と句", {
            {"/pitch/declinationStPerSecond", "自然下降の速さ", "半音/秒", 0, 24, .1, "休止を除いた発話時間に沿って徐々に下げます。", 0, 6},
            {"/pitch/maxDeclinationSt", "自然下降の上限", "半音", 0, 24, .1, "発話全体で下げる最大幅です。", 0, 12},
            {"/pitch/fallPerMoraSt", "モーラごとの下降", "半音", 0, 24, .05, "句の中で下がり、次の句頭で元に戻ります。", 0, 3},
            {"/pitch/maxPhraseFallSt", "句内下降の上限", "半音", 0, 24, .1, "一つのアクセント句の中で下げる最大幅です。", 0, 8},
            {"/pitch/downstepPerAccentSt", "ダウンステップ", "半音", 0, 24, .05, "核のある句の後で次の句を下げます。", 0, 4},
            {"/pitch/maxDownstepSt", "ダウンステップの上限", "半音", 0, 24, .1, "休止までに積み重なる下降の上限です。", 0, 12},
        }},
        {"音の長さと休止", {
            {"/duration/silenceMs", "文の前後の無音", "ms", 5, 10000, 5, "発話の前後それぞれに加える無音です。", 5, 600},
            {"/duration/pauseMs", "読点での休止", "ms", 5, 10000, 5, "「、」で息継ぎする長さです。", 5, 1000},
            {"/duration/longVowelMs", "長音の長さ", "ms", 5, 1000, 1, "「ー」で伸ばす部分の基本長です。", 5, 300},
            {"/duration/minVowelMs", "母音の最低長", "ms", 5, 1000, 1, "速く話しても母音に確保する時間です。", 5, 150},
            {"/duration/minConsonantMs", "子音の最低長", "ms", 5, 1000, 1, "通常の子音に確保する最短時間です。", 5, 150},
        }},
        {"母音の伸縮", {
            {"/duration/referenceMs", "基準の子音長", "ms", 0, 1000, 1, "この長さより長い子音の後では母音を短縮します。", 0, 200},
            {"/duration/compensation", "子音長の補償率", "倍", 0, 1, .01, "子音長と基準の差をどれだけ母音で補うかを決めます。", 0, 1},
            {"/duration/unvoicedScale", "無声化した母音", "倍", .01, 4, .01, "無声化された母音の長さに掛けます。", .01, 2},
            {"/duration/phraseEndScale", "アクセント句末", "倍", .01, 4, .01, "文末を除く句末の母音を伸縮します。", .01, 2.5},
            {"/duration/utteranceEndScale", "発話の終わり", "倍", .01, 4, .01, "文末の母音の長さに掛けます。", .01, 3},
        }},
        {"マイクロプロソディ", {
            {"/microprosody/strength", "補正の強さ", "倍", 0, 4, .01, "0 で無効になります。各音の補正量は「音素別」で設定します。", 0, 4},
            {"/microprosody/decayMs", "母音の補正時間", "ms", 0, 1000, 1, "母音・撥音の入りから中央までの補正時間です。", 0, 150},
            {"/microprosody/leadMs", "有声子音の先行時間", "ms", 0, 1000, 1, "有声子音の末尾から母音の変化につなげます。", 0, 100},
        }},
    };
    return groups;
}

const std::vector<std::string>& Phones() {
    static const auto names = [] {
        std::vector<std::string> all;
        for (const auto& entry : Defaults().at("duration").at("phoneMs").items())
            all.push_back(entry.key());
        return all;
    }();
    return names;
}

std::vector<Field> PhoneFields(const std::string& phone) {
    std::vector<Field> fields = {
        {"/duration/phoneMs/" + phone, "基本の長さ", "ms", 5, 1000, 1,
         "補償・句末の伸縮・最低長を適用する前の値です。", 5, 300}
    };
    const auto& micro = Defaults().at("microprosody");
    if (micro.at("onsetSt").contains(phone))
        fields.push_back({"/microprosody/onsetSt/" + phone, "母音の入りの補正", "半音", -6, 6, .01,
                          "この子音に続く母音の開始時に加える音程差です。", -3, 3});
    if (micro.at("localSt").contains(phone))
        fields.push_back({"/microprosody/localSt/" + phone, "音素内の補正", "半音", -6, 6, .01,
                          "母音や撥音の入りに短い山や谷を作ります。", -3, 3});
    return fields;
}

namespace {
const std::map<std::string, Field>& FieldIndex() {
    static const auto index = [] {
        std::map<std::string, Field> fields;
        for (const auto& group : Sections())
            for (const auto& field : group.fields) fields.emplace(field.key, field);
        for (const auto& phone : Phones())
            for (const auto& field : PhoneFields(phone)) fields.emplace(field.key, field);
        return fields;
    }();
    return index;
}

void CheckObject(const Json& obj, const Json& model, const std::string& parent) {
    if (!obj.is_object())
        throw std::invalid_argument(parent + " に JSON オブジェクトを指定してください。");
    for (const auto& [key, item] : obj.items()) {
        const auto path = parent + "/" + key;
        if (!model.contains(key))
            throw std::invalid_argument("未対応の設定項目です。 " + path);
        const auto& expected = model.at(key);
        if (expected.is_object()) {
            CheckObject(item, expected, path);
        } else if (path == "/type" || path == "/formatVersion") {
            if (item != expected || (path == "/formatVersion" && !item.is_number_integer()))
                throw std::invalid_argument(path + " は " + expected.dump() + " のみ対応しています。");
        } else {
            if (!item.is_number()) throw std::invalid_argument(path + " は数値で指定してください。");
            FieldIndex().at(path).Check(item.get<double>());
        }
    }
}
}

void Validate(const Json& settings) { CheckObject(settings, Defaults(), ""); }

std::string ReadFile(const fs::path& path) {
    std::ifstream input(path, std::ios::binary);
    if (!input) throw std::runtime_error("ファイルを開けません。 " + path.u8string());
    std::string bytes{std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
    if (input.bad()) throw std::runtime_error("読み込みに失敗しました。 " + path.u8string());
    return bytes;
}

Json ReadRules(const fs::path& path) {
    auto data = Json::parse(ReadFile(path));
    nesora::NormalizeProsody(data);
    Validate(data);
    return data;
}

void Document::Load(Json settings) {
    nesora::NormalizeProsody(settings);
    Validate(settings);
    saved_ = current_ = std::move(settings);
    past_.clear();
    future_.clear();
    FinishEdit();
}

void Document::Restore(Json settings) {
    nesora::NormalizeProsody(settings);
    Validate(settings);
    Push(std::move(settings), {});
}

void Document::MarkSaved() {
    saved_ = current_;
    FinishEdit();
}

void Document::Push(Json next, const std::string& mergeKey) {
    if (current_ == next) return;
    if (mergeKey.empty() || editing_ != mergeKey) {
        if (past_.size() >= 150) past_.erase(past_.begin());
        past_.push_back(std::move(current_));
    }
    editing_ = mergeKey;
    current_ = std::move(next);
    future_.clear();
}

void Document::Change(const Field& field, double value, bool merge) {
    field.Check(value);
    if (value == field.Read(current_)) return;
    auto next = current_;
    next[Json::json_pointer(field.key)] = value;
    Push(std::move(next), merge ? field.key : std::string{});
}

void Document::Expand() {
    auto full = Defaults();
    full.merge_patch(current_);
    Push(std::move(full), {});
}

void Document::ResetAll() { Push(Defaults(), {}); }

void Document::Undo() {
    if (!CanUndo()) return;
    future_.push_back(std::move(current_));
    current_ = std::move(past_.back());
    past_.pop_back();
    FinishEdit();
}

void Document::Redo() {
    if (!CanRedo()) return;
    past_.push_back(std::move(current_));
    current_ = std::move(future_.back());
    future_.pop_back();
    FinishEdit();
}
