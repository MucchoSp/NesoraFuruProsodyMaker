#include "Preview.h"
#include <NesoraMakerEngine.h>
#include <NesoraPreviewDictionary.h>
#include <NesoraPreviewPcm.h>
#include <NesoraPreviewRules.h>
#include <memory>
#include <wx/dynlib.h>
#include <wx/filename.h>
#include <wx/log.h>
#include <wx/stdpaths.h>
#include <wx/utils.h>

namespace {
#ifndef _WIN32
fs::path Exe() { return Path(wxStandardPaths::Get().GetExecutablePath()); }
#endif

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

Json Render(const Json& request, std::string& wave, [[maybe_unused]] const fs::path& file = {}) {
    const auto text = request.at("text").get<std::string>();
    if (text.empty() || text.find('\0') != std::string::npos || text.size() > 1023)
        throw std::runtime_error("試聴文を 1 ～ 1023 バイトで入力してください。");
    const auto dict = fs::u8path(request.at("dictionary").get<std::string>());
    if (!dict.is_absolute() || !File(dict / "sys.dic"))
        throw std::runtime_error("Open JTalk の辞書が見つかりません。「設定」から「Open JTalk の辞書を選ぶ」を開き、sys.dic のあるフォルダーを選んでください。");
    wxDynamicLibrary dll;
    const auto voice = fs::u8path(request.value("voice", ""));
    const bool linked = request.contains("voiceDraft");
    const auto data = linked ? Json::parse(request.at("voiceDraft").get<std::string>())
                             : File(voice) ? Json::parse(ReadFile(voice)) : Json::object();
    const auto engineVersion = nesora::maker::LoadEngine(dll, Installation(), data);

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
#ifdef _WIN32
    nesora::preview::WithRules(request.at("rules").dump(), [&](const std::string& path) {
        nesora::preview::WithDictionary(dict, [&](const char* directory) {
            check(NESORA(set_rule_analyzer_from_file)(h, directory, path.c_str()));
        });
    });
#else
    const auto snapshot = Part(file, ".rules");
    Write(snapshot, request.at("rules").dump());
    check(NESORA(set_rule_analyzer_from_file)(h, dict.c_str(), snapshot.u8string().c_str()));
#endif
    const bool aques = request.at("aques").get<bool>();
    const bool adjust = request.at("adjust").get<bool>();
    const bool sound = request.at("sound").get<bool>();
    const auto analyze = aques ? NESORA(analyze_aques) : NESORA(analyze);
    check(analyze(h, text.c_str(), p));
    if (NESORA(prosody_get_frame_count)(p) == 0) throw std::runtime_error("読み上げる音がありません。");
    if (adjust || sound) {
        if (!linked && !File(voice)) throw std::runtime_error("試聴する声が見つかりません。「声を選ぶ」から voice.json を選択してください。");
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
    result["engineVersion"] = engineVersion;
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
        wave = nesora::preview::Pcm(samples, count, NESORA(wave_get_sample_rate)(w));
    }
#undef NESORA
    return result;
}
} // namespace

fs::path Installation() {
    return nesora::maker::Installation();
}

#ifdef _WIN32
int RunMemoryPreview(const wxString& token) {
    return nesora::preview::Channel::Run(token, [](const std::string& json, std::string& wave) {
        return Render(Json::parse(json), wave).dump();
    });
}
#endif

int RunPreview(const fs::path& file) {
    wxLogNull quiet;
    try {
        std::string wave;
        const auto data = Render(Json::parse(ReadFile(file)), wave, file);
        if (!wave.empty()) Write(Part(file, ".wav"), wave);
        Write(Part(file, ".out"), data.dump());
        return 0;
    } catch (const std::exception& e) {
        try { Write(Part(file, ".error"), e.what()); } catch (...) {}
        return 1;
    }
}

PreviewJob* PreviewJob::Start(const Json& request, Callback done) {
    auto job = std::make_unique<PreviewJob>();
    job->done_ = std::move(done);
#ifdef _WIN32
    job->Launch(request.dump());
#else
    const auto temp = wxFileName::CreateTempFileName("nesora-prosody-");
    if (temp.empty()) throw std::runtime_error("作業用ファイルを作成できません。");
    job->file_ = Path(temp);
    Write(job->file_, request.dump());
    const auto exe = Name(Exe());
    const wchar_t* args[] = {exe.wc_str(), L"--preview", temp.wc_str(), nullptr};
    if (!wxExecute(args, wxEXEC_ASYNC | wxEXEC_HIDE_CONSOLE, job.get()))
        throw std::runtime_error("試聴用プロセスを起動できません。");
#endif
    return job.release();
}

void PreviewJob::OnTerminate(int, int status) {
    std::unique_ptr<PreviewJob> release(this);
    if (!done_) return;
    Result result;
    try {
#ifdef _WIN32
        auto reply = Receive(status);
        if (reply.report.empty()) result.error = wxS("試聴用プロセスから結果を取得できませんでした。");
        else if (status) result.error = Text(reply.report);
        else {
            result.data = Json::parse(reply.report);
            result.wave = std::move(reply.wave);
        }
#else
        if (File(Part(file_, ".error"))) result.error = Text(ReadFile(Part(file_, ".error")));
        else if (status != 0) result.error = wxS("合成に失敗しました。声と辞書の設定をご確認ください。");
        else {
            result.data = Json::parse(ReadFile(Part(file_, ".out")));
            if (File(Part(file_, ".wav"))) result.wave = ReadFile(Part(file_, ".wav"));
        }
#endif
    } catch (const std::exception& e) { result.error = Text(e.what()); }
    done_(std::move(result));
}

PreviewJob::~PreviewJob() {
#ifndef _WIN32
    if (file_.empty()) return;
    std::error_code ec;
    for (auto ext : {"", ".out", ".error", ".rules", ".wav"}) fs::remove(Part(file_, ext), ec);
#endif
}
