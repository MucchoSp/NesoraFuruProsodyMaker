#include "Preview.h"
#include <NesoraCAPI.h>
#include <NesoraWave.h>
#include <memory>
#include <wx/dynlib.h>
#include <wx/filename.h>
#include <wx/log.h>
#include <wx/stdpaths.h>
#include <wx/utils.h>

namespace {
fs::path Exe() { return Path(wxStandardPaths::Get().GetExecutablePath()); }

bool File(const fs::path& p) {
    std::error_code ec;
    return fs::is_regular_file(p, ec);
}

void Write(const fs::path& path, const std::string& bytes) {
    std::ofstream output(path, std::ios::binary);
    output.write(bytes.data(), bytes.size());
    output.close();
    if (!output) throw std::runtime_error("試聴用ファイルを書き込めません。");
}

fs::path Part(fs::path base, const char* suffix) { return base += suffix; }

template<class F>
F Api(wxDynamicLibrary& dll, const char* name) {
    auto address = dll.GetSymbol(wxString::FromAscii(name));
    if (!address)
        throw std::runtime_error("prosody.json 対応版の音諳ふる本体が必要です。 " + std::string(name));
    return reinterpret_cast<F>(address);
}

Json Render(const fs::path& file) {
    const auto request = Json::parse(ReadFile(file));
    const auto text = request.at("text").get<std::string>();
    if (text.empty() || text.size() > 1023)
        throw std::runtime_error("試聴文を 1 ～ 1023 バイトで入力してください。");
    const auto dict = fs::u8path(request.at("dictionary").get<std::string>());
    if (!dict.is_absolute() || !File(dict / "sys.dic"))
        throw std::runtime_error("「試聴」メニューから Open JTalk の辞書フォルダーを選択してください。");
    const auto filename = Path(wxDynamicLibrary::CanonicalizeName("NesoraFuruLib"));
    auto library = Exe().parent_path() / filename;
    const auto install = Installation();
    if (!File(library) && !install.empty()) library = install / "nesora" / filename;
    wxDynamicLibrary dll;
    if (!File(library) || !dll.Load(Name(library), wxDL_VERBATIM | wxDL_NOW))
        throw std::runtime_error("韻律制作器と同じ場所に prosody.json 対応版の NesoraFuruLib を置いてください。");

#define NESORA(name) Api<decltype(&nesora_##name)>(dll, "nesora_" #name)
    const auto lastError = NESORA(get_last_error);
    auto check = [lastError](int code) {
        if (code) {
            const auto* error = lastError();
            throw std::runtime_error(error && *error ? error : "音諳ふるの処理に失敗しました。声の形式を確認してください。");
        }
    };
    const auto destroy = NESORA(destroy);
    const auto freeProsody = NESORA(destroy_prosody);
    std::unique_ptr<NesoraHandle, decltype(destroy)> engine(NESORA(create)(), destroy);
    std::unique_ptr<NesoraProsodyHandle, decltype(freeProsody)> prosody(NESORA(create_prosody)(), freeProsody);
    if (!engine || !prosody) throw std::runtime_error("音諳ふるを初期化できません。");
    auto* h = engine.get();
    auto* p = prosody.get();
    const auto snapshot = Part(file, ".rules");
    Write(snapshot, request.at("rules").dump());
    check(NESORA(set_rule_analyzer_from_file)(h, dict.string().c_str(), snapshot.u8string().c_str()));
    const bool aques = request.at("aques").get<bool>();
    const bool adjust = request.at("adjust").get<bool>();
    const bool sound = request.at("sound").get<bool>();
    const auto analyze = aques ? NESORA(analyze_aques) : NESORA(analyze);
    check(analyze(h, text.c_str(), p));
    if (NESORA(prosody_get_frame_count)(p) == 0) throw std::runtime_error("読み上げる音がありません。");
    if (adjust || sound) {
        auto voice = fs::u8path(request.at("voice").get<std::string>());
        const bool linked = request.contains("voiceDraft");
        if (!linked && !File(voice)) throw std::runtime_error("「声を選ぶ」から voice.json を選択してください。");
        const auto data = Json::parse(linked ? request.at("voiceDraft").get<std::string>() : ReadFile(voice));
        if (!data.contains("consonants") || !data.contains("formants"))
            throw std::runtime_error("選んだファイルは音諳ふるの声ではありません。");
        check(NESORA(load_voice_json)(h, data.dump().c_str()));
        if (adjust) check(NESORA(prosody_apply_voice)(h, p));
    }
    size_t size = 0;
    const auto exportJson = NESORA(prosody_export_json);
    check(exportJson(p, nullptr, 0, &size));
    std::vector<char> bytes(size);
    check(exportJson(p, bytes.data(), size, &size));
    auto result = Json::parse(bytes.data());
    if (sound) {
        if (result.at("f0").size() > 6000)
            throw std::runtime_error("試聴は 30 秒までです。文章や音素長を短くしてください。");
        const auto freeWave = NESORA(destroy_wave);
        std::unique_ptr<NesoraWaveHandle, decltype(freeWave)> audio(NESORA(create_wave)(), freeWave);
        auto* w = audio.get();
        if (!w) throw std::runtime_error("波形の初期化に失敗しました。");
        check(NESORA(synthesize_not_adjust_pitch)(h, p, w));
        const auto count = NESORA(wave_get_sample_count)(w);
        const auto samples = NESORA(wave_get_samples)(w);
        if (!count || !samples || !std::all_of(samples, samples + count, [](double s) { return std::isfinite(s); }))
            throw std::runtime_error("有効な波形を生成できませんでした。");
        if (!writeWavFile(Part(file, ".wav"), std::vector<double>(samples, samples + count), NESORA(wave_get_sample_rate)(w)))
            throw std::runtime_error("試聴用の WAV を作成できません。");
    }
#undef NESORA
    return result;
}
} // namespace

fs::path Installation() {
    wxString home;
#ifdef __WXMSW__
    if (wxGetEnv("LOCALAPPDATA", &home)) home += "/Nesora/NesoraFuru";
#elif defined(__WXOSX__)
    home = wxGetHomeDir() + "/Library/Application Support/Nesora/NesoraFuru";
#else
    if (!wxGetEnv("XDG_CONFIG_HOME", &home)) home = wxGetHomeDir() + "/.config";
    home += "/nesora/NesoraFuru";
#endif
    std::ifstream location(Path(home) / "location.txt");
    std::string version, path;
    auto installed = [](const fs::path& p) {
        std::error_code ec;
        return p.is_absolute() && fs::is_directory(p / "dictionaries", ec);
    };
    if (std::getline(location, version) && version == "1" && std::getline(location, path) &&
        installed(fs::u8path(path))) return fs::u8path(path);
    for (auto key : {wxS("NESORA_FURU_PATH"), wxS("NESORA_FURU_ROOT")}) {
        wxString value;
        if (wxGetEnv(key, &value) && installed(Path(value))) return Path(value);
    }
    for (auto dir = Exe().parent_path(); dir.has_relative_path(); dir = dir.parent_path())
        if (installed(dir)) return dir;
    return {};
}

int RunPreview(const fs::path& file) {
    wxLogNull quiet;
    try {
        Write(Part(file, ".out"), Render(file).dump());
        return 0;
    } catch (const std::exception& e) {
        try { Write(Part(file, ".error"), e.what()); } catch (...) {}
        return 1;
    }
}

PreviewJob* PreviewJob::Start(const Json& request, Callback done) {
    auto job = std::make_unique<PreviewJob>();
    job->done_ = std::move(done);
    const auto temp = wxFileName::CreateTempFileName("nesora-prosody-");
    if (temp.empty()) throw std::runtime_error("作業用ファイルを作成できません。");
    job->file_ = Path(temp);
    Write(job->file_, request.dump());
    const auto exe = Name(Exe());
    const wchar_t* args[] = {exe.wc_str(), L"--preview", temp.wc_str(), nullptr};
    if (!wxExecute(args, wxEXEC_ASYNC | wxEXEC_HIDE_CONSOLE, job.get()))
        throw std::runtime_error("試聴用プロセスを起動できません。");
    return job.release();
}

void PreviewJob::OnTerminate(int, int status) {
    std::unique_ptr<PreviewJob> release(this);
    if (!done_) return;
    Result result;
    try {
        if (File(Part(file_, ".error"))) result.error = Text(ReadFile(Part(file_, ".error")));
        else if (status != 0) result.error = wxS("合成に失敗しました。声と辞書の設定をご確認ください。");
        else {
            result.data = Json::parse(ReadFile(Part(file_, ".out")));
            if (File(Part(file_, ".wav"))) result.wave = ReadFile(Part(file_, ".wav"));
        }
    } catch (const std::exception& e) { result.error = Text(e.what()); }
    done_(std::move(result));
}

PreviewJob::~PreviewJob() {
    if (file_.empty()) return;
    std::error_code ec;
    for (auto ext : {"", ".out", ".error", ".rules", ".wav"}) fs::remove(Part(file_, ext), ec);
}
