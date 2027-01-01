#include <NesoraAbout.h>
#include <NesoraFeedback.h>
#include <NesoraDialogs.h>
#include <NesoraBackupHistory.h>
#include <wx/iconbndl.h>
#include <NesoraMakerUi.h>
#include <NesoraTheme.h>
#include "Editor.h"
#include "Graph.h"
#include <wx/choicdlg.h>
#include <wx/display.h>
#include <wx/filename.h>
#include <wx/file.h>
#include <wx/statline.h>
#include <algorithm>
#include <cmath>

namespace feedback = nesora::feedback;
namespace ui = nesora::theme;
namespace {
enum { Folder = wxID_HIGHEST+1, Reset, ExpandRules, JsonView, Voice, Dictionary, BackupHistory, RecoverBackup };
const wxString title = wxString::FromUTF8(nesora::app::name);

wxString StyleLabel(const fs::path& folder) {
    return Text(nesora::styles::Label(nesora::styles::Metadata(folder / "voice.json"), folder));
}

wxString FolderLabel(const fs::path& folder, bool nested) {
    if (!nested) return Name(folder.filename());
    return nesora::makerui::CharacterName(folder) + " / " + StyleLabel(folder);
}

bool IsStyle(const fs::path& dir) {
    const auto container = dir.parent_path();
    return container.filename() == "voices" && container.parent_path().parent_path().filename() == "voices";
}

wxString DocumentLabel(const fs::path& path) {
    const auto folder = path.parent_path();
    const auto character = nesora::makerui::CharacterName(folder);
    if (character.empty()) return Name(folder.filename()) + " / " + Name(path.filename());
    auto label = character + " / " + StyleLabel(folder);
    if (path.filename() != "prosody.json") label += " / " + Name(path.filename());
    return label;
}

wxString Number(double n) {
    return wxString::FromDouble(n, -1);
}

wxButton* Button(wxWindow* parent, const wxString& text, std::function<void()> action, int width = 0) {
    auto* b = new wxButton(parent, wxID_ANY, text, wxDefaultPosition, wxDefaultSize, width ? wxBU_EXACTFIT : 0);
    ui::SizeButton(b);
    if (width) b->SetMinSize(wxSize(std::max(parent->FromDIP(width), b->GetBestSize().x), b->GetMinSize().y));
    b->Bind(wxEVT_BUTTON, [action](wxCommandEvent&) { action(); });
    return b;
}
}

class Knob final : public wxPanel {
public:
    Knob(wxWindow* parent, Document& doc, const Field& field, std::function<void()> changed)
        : wxPanel(parent), doc_(doc), changed_(std::move(changed)) {
        ui::Page(this);
        const int gap = FromDIP(ui::gap);
        auto* layout = new wxBoxSizer(wxVERTICAL);
        auto* head = new wxBoxSizer(wxHORIZONTAL);
        label_ = ui::Label(this, {}, ui::Type::Section, wxST_ELLIPSIZE_END);
        head->Add(label_, 1, wxALIGN_CENTER_VERTICAL | wxRIGHT, gap);
        value_ = new wxTextCtrl(this, wxID_ANY, {}, wxDefaultPosition, FromDIP(wxSize(76, -1)),
                                wxTE_RIGHT | wxTE_PROCESS_ENTER);
        ui::Paint(value_, ui::Surface::Content);
        head->Add(value_, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, gap);
        unit_ = ui::Label(this, {}, ui::Type::Note, wxST_ELLIPSIZE_END);
        unit_->SetMinSize(wxSize(FromDIP(52), unit_->GetCharHeight()));
        head->Add(unit_, 0, wxALIGN_CENTER_VERTICAL);
        reset_ = Button(this, wxS("初期値"), [this] {
            doc_.Change(field_, field_.Default(), false);
            UpdateValue();
            changed_();
        }, 60);
        head->Add(reset_, 0, wxALIGN_CENTER_VERTICAL);
        layout->Add(head, 0, wxEXPAND);
        slider_ = new wxSlider(this, wxID_ANY, 0, 0, 100);
        layout->Add(slider_, 0, wxEXPAND | wxTOP, FromDIP(ui::tight));
        help_ = ui::Label(this, {}, ui::Type::Note, wxST_ELLIPSIZE_END);
        layout->Add(help_, 0, wxEXPAND);
        SetSizer(layout);
        slider_->Bind(wxEVT_SLIDER, [this](wxCommandEvent&) {
            auto v = field_.sliderMin + slider_->GetValue() * field_.step;
            v = std::clamp(std::round(v * 10000.) / 10000., field_.min, field_.max);
            doc_.Change(field_, v, wxGetMouseState().LeftIsDown());
            UpdateValue();
            changed_();
        });
        slider_->Bind(wxEVT_SCROLL_CHANGED, [this](wxScrollEvent& e) { doc_.FinishEdit(); e.Skip(); });
        slider_->Bind(wxEVT_KILL_FOCUS, [this](wxFocusEvent& e) { doc_.FinishEdit(); e.Skip(); });
        value_->Bind(wxEVT_TEXT, [this](wxCommandEvent&) {
            double v;
            if (!value_->GetValue().ToDouble(&v) || !std::isfinite(v) || v < field_.min || v > field_.max) {
                ui::Validate(value_, false);
                help_->SetLabel(wxS("入力範囲　") + Number(field_.min) + wxS(" ～ ") + Number(field_.max));
                return;
            }
            doc_.Change(field_, v, true);
            UpdateValue(false);
            changed_();
        });
        value_->Bind(wxEVT_TEXT_ENTER, [this](wxCommandEvent&) {
            doc_.FinishEdit();
            UpdateValue();
            value_->SelectAll();
        });
        value_->Bind(wxEVT_KILL_FOCUS, [this](wxFocusEvent& e) {
            doc_.FinishEdit();
            UpdateValue();
            e.Skip();
        });
        SetField(field);
    }

    void SetField(const Field& field) {
        field_ = field;
        slider_->SetRange(0, int(std::lround((field_.sliderMax - field_.sliderMin) / field_.step)));
        label_->SetLabel(Text(field.label));
        unit_->SetLabel(Text(field.unit));
        value_->SetName(Text(field.label));
        slider_->SetName(Text(field.label));
        reset_->SetName(Text(field.label) + wxS("を初期値に戻す"));
        reset_->SetToolTip(wxS("初期値に戻す　") + Number(field.Default()) + " " + Text(field.unit));
        const auto tip = Text(field.key) + "\n" + Text(field.help) + "\n"
            + wxS("数値の範囲　") + Number(field.min) + wxS(" ～ ") + Number(field.max);
        for (wxWindow* element : std::vector<wxWindow*>{label_, help_, value_, slider_})
            element->SetToolTip(tip);
        UpdateValue();
    }

    void UpdateValue(bool updateText = true) {
        auto v = field_.Read(doc_.Current());
        if (updateText) value_->ChangeValue(Number(v));
        ui::Validate(value_, true);
        help_->SetLabel(Text(field_.help));
        ui::ShowState(label_, v == field_.Default() ? ui::State::Normal : ui::State::Active);
        reset_->Enable(v != field_.Default());
        slider_->SetValue(int(std::lround((std::clamp(v, field_.sliderMin, field_.sliderMax)
                                          - field_.sliderMin) / field_.step)));
    }

private:
    Field field_;
    Document& doc_;
    std::function<void()> changed_;
    wxStaticText *label_, *unit_, *help_;
    wxTextCtrl* value_;
    wxSlider* slider_;
    wxButton* reset_;
};

void Editor::BuildControls(wxWindow* parent, wxSizer* layout) {
    const int gap = FromDIP(ui::gap), tight = FromDIP(ui::tight), inset = FromDIP(ui::inset);
    tabs_ = new wxNotebook(parent, wxID_ANY);
    tabs_->SetFont(ui::Font(ui::Type::Body));
    auto changed = [this] { Edited(); };
    for (const auto& section : Sections()) {
        auto* page = new wxPanel(tabs_);
        ui::Page(page);
        auto* outer = new wxBoxSizer(wxVERTICAL);
        auto* grid = new wxGridSizer(2, inset, FromDIP(2 * ui::margin));
        for (const auto& field : section.fields) {
            auto* knob = new Knob(page, doc_, field, changed);
            grid->Add(knob, 1, wxEXPAND);
            knobs_.push_back(knob);
        }
        outer->Add(grid, 0, wxEXPAND | wxALL, inset);
        page->SetSizer(outer);
        tabs_->AddPage(page, Text(section.title));
    }

    phonePage_ = new wxPanel(tabs_);
    ui::Page(phonePage_);
    auto* row = new wxBoxSizer(wxHORIZONTAL);
    auto* left = new wxBoxSizer(wxVERTICAL);
    auto* heading = new wxBoxSizer(wxHORIZONTAL);
    heading->Add(ui::Label(phonePage_, wxS("音素を選択"), ui::Type::Section), 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, inset);
    heading->Add(ui::Label(phonePage_, wxS("大文字の母音は無声化"), ui::Type::Note), 0, wxALIGN_CENTER_VERTICAL);
    left->Add(heading, 0, wxBOTTOM, gap);
    auto* vowels = new wxGridSizer(6, tight, tight);
    auto* consonants = new wxGridSizer(8, tight, tight);
    const auto& onset = Defaults().at("microprosody").at("onsetSt");
    auto buttons = Phones();
    // Keep the five vowels, N and the corresponding unvoiced row together.
    buttons.erase(std::remove_if(buttons.begin(), buttons.end(), [&](const auto& p) {
        return p == "N" || p == "cl";
    }), buttons.end());
    buttons.insert(buttons.begin()+5, "N");
    buttons.insert(buttons.begin()+11, "cl");
    for (const auto& phone : buttons) {
        auto* b = Button(phonePage_, Text(phone), [this, phone] { SelectPhone(phone); }, 40);
        b->SetName(wxS("音素 ") + Text(phone));
        (onset.contains(phone) ? consonants : vowels)->Add(b, 0, wxEXPAND);
        phoneButtons_.push_back(b);
    }
    left->Add(vowels, 0, wxEXPAND | wxBOTTOM, gap);
    left->Add(consonants, 0, wxEXPAND);
    row->Add(left, 1, wxEXPAND | wxALL, inset);
    auto* right = new wxBoxSizer(wxVERTICAL);
    phoneHeading_ = ui::Label(phonePage_, {}, ui::Type::Section, wxST_ELLIPSIZE_END);
    right->Add(phoneHeading_, 0, wxEXPAND | wxBOTTOM, gap);
    const auto initial = PhoneFields("k");
    length_ = new Knob(phonePage_, doc_, initial.front(), changed);
    effect_ = new Knob(phonePage_, doc_, initial.back(), changed);
    knobs_.push_back(length_);
    knobs_.push_back(effect_);
    right->Add(length_, 0, wxEXPAND | wxBOTTOM, inset);
    right->Add(effect_, 0, wxEXPAND);
    row->Add(right, 1, wxEXPAND | wxALL, inset);
    phonePage_->SetSizer(row);
    tabs_->AddPage(phonePage_, wxS("音素別"));
    layout->Add(tabs_, 0, wxEXPAND);
    SelectPhone("k");
    tabs_->ChangeSelection(0);
}

void Editor::SelectPhone(const std::string& phone) {
    if (phone == "pau" || phone == "sil") {
        tabs_->SetSelection(2);
        return;
    }
    if (std::find(Phones().begin(), Phones().end(), phone) == Phones().end()) return;
    doc_.FinishEdit();
    selectedPhone_ = phone;
    auto fields = PhoneFields(phone);
    length_->SetField(fields.front());
    if (fields.size() > 1) effect_->SetField(fields.back());
    effect_->Show(fields.size() > 1);
    phoneHeading_->SetLabelText(wxS("選択中の音素　/") + Text(phone) + "/");
    const bool system = ui::UseSystemColours();
    for (auto* b : phoneButtons_) {
        const bool selected = b->GetLabel() == Text(phone);
        b->SetBackgroundColour(selected && !system ? wxColour("#E3EDFC") : wxNullColour);
        b->SetForegroundColour(selected && !system ? ui::StateColour(ui::State::Active) : wxNullColour);
        b->SetFont(ui::Font(selected ? ui::Type::Section : ui::Type::Body));
        b->Refresh();
    }
    tabs_->SetSelection(tabs_->GetPageCount() - 1);
    phonePage_->Layout();
    length_->Layout();
    effect_->Layout();
    phonePage_->Refresh();
}

Editor::Editor(const fs::path& initial) : wxFrame(nullptr, wxID_ANY, title), linkTimer_(this), timer_(this), playing_(this) {
#ifdef __WXMSW__
    SetIcons(wxIconBundle(wxS("NESORA_APP_ICON"), nullptr));
#endif
    auto* parent = new wxScrolledWindow(this, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxHSCROLL | wxVSCROLL | wxTAB_TRAVERSAL);
    ui::Page(parent);
    const int gap = FromDIP(ui::gap), inset = FromDIP(ui::inset);
    auto* layout = new wxBoxSizer(wxVERTICAL);
    auto* header = ui::DocumentHeader(parent, title_, modified_, ui::App::Prosody, wxS("新しい韻律"));
    auto tool = [&](const wxString& name, int id) {
        auto* b = Button(parent, name, [this, id] { ProcessCommand(id); });
        header->Add(b, 0, wxALIGN_CENTER_VERTICAL);
        return b;
    };
    undo_ = tool(wxS("元に戻す"), wxID_UNDO);
    header->AddSpacer(gap);
    redo_ = tool(wxS("やり直す"), wxID_REDO);
    header->AddSpacer(FromDIP(ui::margin));
    tool(wxS("開く…"), wxID_OPEN);
    header->AddSpacer(gap);
    tool(wxS("保存"), wxID_SAVE);
    header->AddSpacer(gap);
    tool(wxS("JSON 表示"), JsonView);
    layout->Add(header, 0, wxEXPAND | wxBOTTOM, inset);

    preview_ = new nesora::makerui::PreviewControls(parent, nesora::backups::Kind::Prosody);
    preview_->inspect = [this] {
        const auto index = voice_->GetSelection();
        const auto path = index == wxNOT_FOUND ? fs::path{} : voices_.at(index);
        const bool paired = !link_.Peer().empty();
        const auto data = paired ? nlohmann::json::parse(link_.Peer(), nullptr, false)
                                 : nesora::styles::Metadata(path);
        return nesora::makerui::PreviewStatus::Check(false, path, data, dictionary_, paired);
    };
    preview_->listen = [this](bool saved) { Start(true, saved); };
    preview_->cancel = [this] { Stop(); };
    preview_->changed = [this] { ContextChanged(); };
    preview_->samples = [this]() -> nesora::makerui::Samples {
        if (UpdateLink()) Schedule();
        if (!link_.Peer().empty())
            return nesora::makerui::VoiceSamples(Json::parse(link_.Peer(), nullptr, false));
        const auto index = voice_->GetSelection();
        if (index == wxNOT_FOUND) return {};
        return nesora::makerui::VoiceSamples(nesora::styles::Metadata(voices_.at(index)));
    };

    // Only the prosody editor can audition another voice.
    voice_ = new wxChoice(preview_, wxID_ANY);
    voice_->SetMinSize(FromDIP(wxSize(132, -1)));
    voice_->SetName(wxS("試聴する声"));
    preview_->actions->Add(voice_, 1, wxALIGN_CENTER_VERTICAL | wxRIGHT, gap);
    preview_->actions->Add(Button(preview_, wxS("声を選ぶ…"), [this] { PickVoice(); }),
                           0, wxALIGN_CENTER_VERTICAL | wxRIGHT, gap);
    adjust_ = new wxCheckBox(preview_, wxID_ANY, wxS("声の音程補正"));
    adjust_->SetToolTip(wxS("voice.json の matchVoiceF0 と intonationScale をグラフと試聴に適用します。"));
    preview_->actions->Add(adjust_, 0, wxALIGN_CENTER_VERTICAL);
    layout->Add(preview_, 0, wxEXPAND | wxBOTTOM, inset);

    auto* preview = new wxPanel(parent);
    ui::Paint(preview, ui::Surface::Content);
    auto* box = new wxBoxSizer(wxVERTICAL);
    auto* legend = new wxBoxSizer(wxHORIZONTAL);
    const int item = wxALIGN_CENTER_VERTICAL | wxRIGHT;
    legend->Add(ui::Label(preview, wxS("基本周波数 F0（Hz）"), ui::Type::Section), 0, item, inset);
    keys_ = new wxBoxSizer(wxHORIZONTAL);
    keys_->Add(ui::CurveKey(preview, wxS("編集中"), false, &curveLabel_), 0, item, inset);
    baselineKey_ = ui::CurveKey(preview, wxS("保存時"), true);
    keys_->Add(baselineKey_, 0, item, inset);
    auto* nucleus = ui::Label(preview, wxS("◆ アクセント核"), ui::Type::Note);
    ui::ShowState(nucleus, ui::State::Warning);
    keys_->Add(nucleus, 0, item, inset);
    keys_->ShowItems(false);
    legend->Add(keys_, 0, wxALIGN_CENTER_VERTICAL);
    readout_ = ui::Label(preview, {}, ui::Type::Note, wxST_ELLIPSIZE_END);
    legend->Add(readout_, 1, item, gap);
    detail_ = ui::Label(preview, {}, ui::Type::Note, wxST_ELLIPSIZE_END | wxALIGN_RIGHT);
    detail_->SetMinSize(wxSize(FromDIP(152), detail_->GetCharHeight()));
    legend->Add(detail_, 0, wxALIGN_CENTER_VERTICAL);
    failure_ = Button(preview, wxS("エラーの詳細…"), [this] {
        const auto problem = feedback::PreviewProblem(analysisError_, false, Name(path_));
        previewFailureStatus_ = problem.Summary();
        feedback::Show(this, problem, true);
    });
    failure_->Hide();
    legend->Add(failure_, 0, wxALIGN_CENTER_VERTICAL);
    box->Add(legend, 0, wxEXPAND | wxLEFT | wxRIGHT | wxTOP, inset);
    graph_ = new Graph(preview);
    graph_->SetToolTip(wxS("グラフにマウスを重ねると長さと音程を表示します。クリックで音素を編集できます。"));
    graph_->select = [this](const std::string& p) { SelectPhone(p); };
    graph_->inspect = [this](const wxString& s) { readout_->SetLabel(s); };
    box->Add(graph_, 1, wxEXPAND | wxBOTTOM, FromDIP(ui::tight));
    preview->SetSizer(box);
    layout->Add(preview, 1, wxEXPAND | wxBOTTOM, inset);
    BuildControls(parent, layout);
    auto* page = ui::Padded(parent, layout);
    nesora::Scrollable(parent, page, wxSize(824, 570));
    feedback::Install(this, true);
    feedback::Info(this, wxS("新しい韻律を作成しました。"));
    BuildMenus();
    DiscoverVoices();
    defaultVoice_ = voice_->GetSelection();
    const auto& prefs = preview_->settings.prefs;
    preview_->Restore(prefs);
    const auto phone = prefs.Text("phone");
    if (!phone.empty()) SelectPhone(phone);
    prefs.SelectTab(tabs_);
    directory_ = prefs.Directory("directory", directory_);
    defaultDictionary_ = dictionary_;
    const auto custom = prefs.Directory("dictionary");
    std::error_code ec;
    if (!custom.empty() && fs::is_regular_file(custom / "sys.dic", ec)) dictionary_ = custom;
    if (prefs.Flag("manualAdjust")) {
        manualAdjust_ = true;
        adjust_->SetValue(prefs.Flag("adjust"));
    }
    const auto previous = prefs.Text("voice");
    for (size_t i = 0; i < voices_.size(); ++i)
        if (voices_[i].u8string() == previous) voice_->SetSelection(int(i));
    Bind(wxEVT_TIMER, [this](wxTimerEvent&) { Start(false); }, timer_.GetId());
    Bind(wxEVT_TIMER, [this](wxTimerEvent&) {
        const auto elapsed = watch_.Time();
        if (!preview_->PlayingWave()) return;
        if (elapsed >= preview_->PlaybackMs()) {
            playing_.Stop();
            graph_->Cursor(-1);
            preview_->SetRunning(false);
            if (playingSaved_) Schedule();
            feedback::Completed(this);
        } else graph_->Cursor(elapsed / 1000.);
    }, playing_.GetId());
    voice_->Bind(wxEVT_CHOICE, [this](wxCommandEvent&) {
        preview_->ClearWave();
        ContextChanged();
    });
    adjust_->Bind(wxEVT_CHECKBOX, [this](wxCommandEvent&) { manualAdjust_ = true; ContextChanged(); });
    preview_->share->Bind(wxEVT_CHECKBOX, [this](wxCommandEvent&) { ContextChanged(); });
    Bind(wxEVT_TIMER, [this](wxTimerEvent&) {
        if (UpdateLink()) Schedule();
    }, linkTimer_.GetId());
    Bind(wxEVT_CLOSE_WINDOW, [this](wxCloseEvent& e) {
        if (e.CanVeto() && !Confirm()) { e.Veto(); return; }
        SaveSettings();
        e.Skip();
    });
    const int preferredHeight = std::max(760, ToDIP(page->GetMinSize().y) + 42);
    preview_->settings.RestoreWindow(this, wxSize(1080, preferredHeight));
    Sync();
    if (!initial.empty()) Open(initial);
    linkTimer_.Start(180);
}

bool Editor::SaveSettings() {
    auto data = preview_->Settings();
    data["tab"] = tabs_->GetSelection();
    data["phone"] = selectedPhone_;
    data["directory"] = directory_.u8string();
    if (dictionary_ != defaultDictionary_) data["dictionary"] = dictionary_.u8string();
    if (manualAdjust_) {
        data["manualAdjust"] = true;
        data["adjust"] = adjust_->IsChecked();
    }
    const int index = voice_->GetSelection();
    if (index != wxNOT_FOUND) data["voice"] = voices_[index].u8string();
    return preview_->settings.Save(this, std::move(data));
}

void Editor::BuildMenus() {
    auto* menus = new wxMenuBar;
    auto* file = new wxMenu;
    file->Append(wxID_NEW, wxS("新規作成\tCtrl+N"));
    file->Append(wxID_OPEN, wxS("開く…\tCtrl+O"));
    file->Append(Folder, wxS("フォルダーを開く…\tCtrl+Shift+O"));
    auto* recent = new wxMenu;
    file->AppendSubMenu(recent, wxS("最近使用したファイル"));
    preview_->settings.BindRecentMenu(recent, [this](fs::path path) { Open(path); });
    file->AppendSeparator();
    file->Append(wxID_SAVE, wxS("保存\tCtrl+S"));
    file->Append(ExpandRules, wxS("全パラメーターを展開して保存…"));
    file->Append(wxID_SAVEAS, wxS("名前を付けて保存…\tCtrl+Shift+S"));
    file->Append(BackupHistory, wxS("バックアップ履歴…"));
    file->Append(RecoverBackup, wxS("バックアップから復旧…"));
    file->AppendSeparator();
    file->Append(wxID_EXIT, wxS("終了"));
    menus->Append(file, wxS("ファイル(&F)"));
    auto* edit = new wxMenu;
    edit->Append(wxID_UNDO, wxS("元に戻す\tCtrl+Z"));
    edit->Append(wxID_REDO, wxS("やり直す\tCtrl+Y"));
    edit->AppendSeparator();
    edit->Append(Reset, wxS("すべて初期値に戻す"));
    edit->Append(JsonView, wxS("保存する JSON を表示…"));
    menus->Append(edit, wxS("編集(&E)"));
    preview_->AddMenu(menus);
    auto* settings = new wxMenu;
    settings->Append(Voice, wxS("試聴する声を選ぶ…"));
    nesora::makerui::CheckItem(settings, wxS("声の音程補正"), adjust_);
    settings->AppendSeparator();
    settings->Append(Dictionary, wxS("Open JTalk の辞書を選ぶ…"));
    preview_->AddSettings(this, settings, [this] {
        manualAdjust_ = false;
        dictionary_ = defaultDictionary_;
        const auto home = Installation();
        directory_ = home.empty() ? fs::path{} : home / "voices";
        if (voice_->GetSelection() != defaultVoice_) preview_->ClearWave();
        voice_->SetSelection(defaultVoice_);
        SelectPhone("k");
        tabs_->SetSelection(0);
        ContextChanged();
    }, [this] { return SaveSettings(); });
    menus->Append(settings, wxS("設定(&S)"));
    nesora::app::AddHelp(this, menus, ui::App::Prosody,
        wxS("Ctrl+O で韻律ファイル、Ctrl+Shift+O で話し方のフォルダーを開きます。\n")
        wxS("設定を調整し、F5 または入力欄の外で Space を押すと試聴できます。\n")
        wxS("「例文」から試聴文を選べます。入力欄では Enter で読み上げ、Shift+Enter で改行します。\n")
        wxS("Shift+F5 で保存時の韻律と比較できます。停止は Esc です。\n")
        wxS("直前に試聴した音声は Ctrl+Shift+E で WAV に書き出せます。\n")
        wxS("「ファイル」の「バックアップ履歴」で上書き前の韻律を復元できます。\n")
        wxS("開けない韻律は「バックアップから復旧」で元の場所を指定し、別の場所に復元できます。\n")
        wxS("元に戻すには Ctrl+Z、やり直すには Ctrl+Y または Ctrl+Shift+Z を使います。\n")
        wxS("タイトルの * は未保存の変更です。Ctrl+S で保存します。"), &engineVersion_);
    SetMenuBar(menus);
    Bind(wxEVT_CHAR_HOOK, [this](wxKeyEvent& e) {
        if (preview_->input->HasFocus() && e.GetModifiers() == wxMOD_CONTROL &&
            (e.GetKeyCode() == 'Z' || e.GetKeyCode() == 'Y'))
            History(e.GetKeyCode() == 'Y');
        else if (e.GetKeyCode() == 'Z' && e.GetModifiers() == (wxMOD_CONTROL | wxMOD_SHIFT))
            History(true);
        else if (nesora::makerui::PlayOnSpace(e, preview_->play)) {
            if (!e.IsAutoRepeat()) Start(true);
        } else e.Skip();
    });
    Bind(wxEVT_MENU, [this](wxCommandEvent& e) {
        switch (e.GetId()) {
        case wxID_NEW:
            if (Confirm()) {
                preview_->ClearWave();
                path_.clear();
                failedOpen_.clear();
                source_.reset();
                fileLabel_.clear();
                baseline_.clear();
                doc_.Load(Defaults());
                Sync();
                feedback::Info(this, wxS("新しい韻律を作成しました。"));
            }
            break;
        case wxID_OPEN: PickFile(false); break;
        case Folder: PickFile(true); break;
        case wxID_SAVE: Save(false); break;
        case ExpandRules:
            if (nesora::dialogs::Confirm(this, wxS("全パラメーターの保存"),
                    wxS("「") + DocumentName() + wxS("」の韻律を全項目保存しますか？"),
                    wxS("保存"), wxS("省略した項目を現在の初期値で補います。")))
                Save(false, true);
            break;
        case wxID_SAVEAS: Save(true); break;
        case BackupHistory: ShowBackups(); break;
        case RecoverBackup: ShowBackups(true); break;
        case wxID_EXIT: Close(); break;
        case wxID_UNDO: History(false); break;
        case wxID_REDO: History(true); break;
        case Reset: doc_.ResetAll(); Sync(); break;
        case JsonView: ShowJson(); break;
        case Voice: PickVoice(); break;
        case Dictionary: {
            wxDirDialog dlg(this, wxS("sys.dic のある辞書フォルダー"), Name(dictionary_), wxDD_DIR_MUST_EXIST);
            if (dlg.ShowModal() == wxID_OK) {
                dictionary_ = Path(dlg.GetPath());
                ContextChanged();
            }
            break;
        }
        default: e.Skip();
        }
    });
}

void Editor::Sync() {
    for (auto* knob : knobs_) knob->UpdateValue();
    Edited();
}

wxString Editor::DocumentName() const {
    return path_.empty() ? wxString(wxS("新しい韻律")) : fileLabel_;
}

void Editor::Edited() {
    const auto name = DocumentName();
    title_->SetLabelText(name);
    title_->SetToolTip(path_.empty() ? name : name + "\n" + Name(path_));
    SetTitle(nesora::makerui::Title(name, doc_.Dirty()));
    undo_->Enable(doc_.CanUndo());
    redo_->Enable(doc_.CanRedo());
    if (modified_->Show(doc_.Dirty())) modified_->GetParent()->Layout();
    preview_->SetDocument(true, doc_.Dirty());
    GetMenuBar()->Enable(wxID_UNDO, doc_.CanUndo());
    GetMenuBar()->Enable(wxID_REDO, doc_.CanRedo());
    GetMenuBar()->Enable(BackupHistory, !path_.empty() || !failedOpen_.empty());
    UpdateLink();
    Schedule();
}

void Editor::History(bool redo) {
    if (preview_->input->HasFocus()) {
        if (redo) preview_->input->Redo(); else preview_->input->Undo();
        return;
    }
    if (redo) doc_.Redo(); else doc_.Undo();
    Sync();
}

bool Editor::Confirm() {
    if (!doc_.Dirty()) return true;
    const int answer = nesora::dialogs::Unsaved(this, DocumentName(), wxS("韻律"));
    return answer == wxID_NO || (answer == wxID_YES && Save(false));
}

void Editor::ShowBackups(bool choose) {
    using namespace nesora::backups;
    auto target = path_.empty() ? failedOpen_ : path_;
    if (choose) target = ChooseOriginal(this, Kind::Prosody, failedOpen_.empty() ? target : failedOpen_);
    if (target.empty()) return;
    auto describe = [](const std::string& bytes) {
        Document backup;
        backup.Load(Json::parse(bytes));
        const auto& rules = backup.Current();
        auto value = [&](const char* key) {
            const Json::json_pointer path(key);
            return Number((rules.contains(path) ? rules : Defaults()).at(path).get<double>());
        };
        return wxS("基準音程 ") + value("/pitch/baseHz") + wxS(" Hz　読点の無音 ") +
               value("/duration/pauseMs") + wxS(" ms");
    };
    if (choose || path_.empty()) {
        ShowHistory(this, Kind::Prosody, target, Name(target), false, preview_->settings.backup, describe);
        return;
    }
    ShowHistory(this, Kind::Prosody, path_, DocumentName(), doc_.Dirty(),
        preview_->settings.backup, describe, [this](const std::string& bytes) {
            doc_.Restore(Json::parse(bytes));
            Sync();
            feedback::Info(this, doc_.Dirty() ? wxS("韻律を復元しました。確認後に保存してください。")
                                             : wxS("復元した韻律は保存済みの内容と同じです。"));
        });
}

bool Editor::Save(bool saveAs, bool expand) {
    using namespace nesora::dialogs;
    try {
        // Don't alter the live document or its undo history if saving is cancelled.
        auto prepared = doc_;
        if (expand) prepared.Expand();
        ::Validate(prepared.Current());
        const auto bytes = prepared.Current().dump(2) + "\n";
        for (;;) {
            auto path = path_;
            if (saveAs || path.empty()) {
                wxFileDialog dialog(this, wxS("名前を付けて保存"), Name(directory_),
                                    path.empty() ? wxString("prosody.json") : Name(path.filename()),
                                    "JSON (*.json)|*.json", wxFD_SAVE);
                if (dialog.ShowModal() != wxID_OK) return false;
                path = Path(dialog.GetPath());
            }
            const auto name = Name(path.filename()).Lower();
            if (name == "voice.json" || name == "profile.json")
                throw std::runtime_error("声やプロフィールを上書きできません。prosody.json など別の名前を指定してください。");

            const bool current = SameFile(path, path_);
            const auto expected = current ? source_ : ReadSnapshot(path);
            if (!current && expected) {
                // Validate the exact bytes we will later compare before replacing.
                try {
                    Document destination;
                    destination.Load(Json::parse(*expected));
                } catch (const std::exception& e) {
                    feedback::Error(this, wxS("韻律を上書きできません"), Text(e.what()),
                        wxS("保存先の韻律は変更していません。別のファイル名を指定してください。"), Name(path));
                    return false;
                }
                if (!Overwrite(this, Name(path))) return false;
            }
            if (current && expected && !prepared.Dirty() && ReadSnapshot(path) == expected &&
                Json::parse(*expected) == prepared.Current()) return true;
            if (nesora::backups::Save(this, nesora::backups::Kind::Prosody, path, bytes, expected,
                                      preview_->settings.backup)) {
                if (!current) preview_->ClearWave();
                path_ = path;
                failedOpen_.clear();
                preview_->settings.Record(path);
                directory_ = path.parent_path();
                fileLabel_ = DocumentLabel(path);
                source_ = bytes;
                doc_ = std::move(prepared);
                doc_.MarkSaved();
                baseline_.clear();
                Edited();
                feedback::Info(this, DocumentName() + wxS("の韻律を保存しました。"));
                return true;
            }
            if (current) {
                const auto choice = ExternalChange(this, DocumentName() + wxS(" の韻律"), Name(path_));
                if (choice == Resolution::Reload) {
                    try { LoadDocument(path_, false); }
                    catch (const std::exception& e) {
                        feedback::Error(this, wxS("韻律を再読み込みできません"), Text(e.what()),
                            wxS("ファイルの場所と内容を確認するか、編集中の韻律を別名で保存してください。"), Name(path_));
                    }
                    // Stay on the reloaded document, even during a close/open request.
                    return false;
                }
                if (choice != Resolution::SaveAs) return false;
            } else if (!nesora::dialogs::Confirm(this, wxS("保存先の変更"), wxS("確認中に保存先が変更されました。"),
                                wxS("名前を付けて保存…"), Name(path))) return false;
            saveAs = true;
        }
    } catch (const std::exception& e) {
        feedback::Error(this, wxS("韻律を保存できません"), Text(e.what()),
            wxS("保存先の書き込み権限と空き容量を確認し、必要に応じて別名で保存してください。"), DocumentName());
        return false;
    }
}

void Editor::PickFile(bool folder) {
    if (folder) {
        wxDirDialog dialog(this, wxS("キャラクターまたは話し方のフォルダーを開く"), Name(directory_), wxDD_DIR_MUST_EXIST);
        if (dialog.ShowModal() == wxID_OK) Open(Path(dialog.GetPath()));
    } else {
        wxFileDialog dialog(this, wxS("韻律を開く"), Name(directory_), "prosody.json",
                            "JSON (*.json)|*.json", wxFD_OPEN | wxFD_FILE_MUST_EXIST);
        if (dialog.ShowModal() == wxID_OK) Open(Path(dialog.GetPath()));
    }
}

void Editor::Open(fs::path path) {
    try {
        path = fs::absolute(path).lexically_normal();
        if (path.filename().empty()) path = path.parent_path();
        if (path.filename() == "voice.json" && fs::is_regular_file(path)) path = path.parent_path();
        const bool folder = fs::is_directory(path);
        if (folder) {
            if (!fs::is_regular_file(path / "voice.json")) {
                const auto styles = nesora::styles::List(path);
                if (styles.size() == 1) path = styles.front();
                else if (!styles.empty()) {
                    wxArrayString choices;
                    for (const auto& style : styles) choices.Add(StyleLabel(style));
                    const int chosen = wxGetSingleChoiceIndex(wxS("編集する話し方を選んでください。"),
                                                              Name(path.filename()), choices, this);
                    if (chosen == wxNOT_FOUND) return;
                    path = styles[chosen];
                }
            }
            path /= "prosody.json";
        }
        if (!Confirm()) return;
        const bool fresh = folder && !fs::exists(path);
        if (fresh && !fs::is_regular_file(path.parent_path() / "voice.json"))
            throw std::runtime_error("voice.json または prosody.json のあるフォルダーを選択してください。");
        LoadDocument(path, fresh);
    } catch (const std::exception& e) {
        failedOpen_ = path;
        GetMenuBar()->Enable(BackupHistory, !path_.empty() || !failedOpen_.empty());
        feedback::Error(this, wxS("韻律を読み込めません"), Text(e.what()),
            wxS("場所と形式を確認してください。履歴があれば「ファイル」→「バックアップから復旧」で別の場所に復元できます。"), Name(path));
    }
}

void Editor::LoadDocument(const fs::path& path, bool fresh) {
    std::optional<std::string> bytes;
    if (!fresh) bytes = ReadFile(path);
    auto label = DocumentLabel(path);
    const auto voice = path.parent_path() / "voice.json";
    const bool hasVoice = fs::is_regular_file(voice);
    doc_.Load(fresh ? Defaults() : Json::parse(*bytes));
    failedOpen_.clear();
    preview_->ClearWave();
    source_ = std::move(bytes);
    baseline_.clear();
    path_ = path;
    directory_ = path.parent_path();
    fileLabel_ = label;
    if (fresh) fileLabel_ += wxS(" （新規）");
    else preview_->settings.Record(path);
    if (hasVoice) ChooseVoice(voice);
    Sync();
    feedback::Info(this, DocumentName() + (fresh
        ? wxS("の韻律を作成しました。以前の内容は「ファイル」→「バックアップから復旧」で探せます。")
        : wxS("の韻律を読み込みました。")));
}

void Editor::ShowJson() {
    wxDialog dialog(this, wxID_ANY, wxS("保存する JSON"), wxDefaultPosition, FromDIP(wxSize(620, 580)),
                    wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER);
    auto* box = new wxBoxSizer(wxVERTICAL);
    ui::Page(&dialog);
    auto* view = new wxTextCtrl(&dialog, wxID_ANY, Text(doc_.Current().dump(2)),
        wxDefaultPosition, wxDefaultSize, wxTE_MULTILINE | wxTE_READONLY | wxHSCROLL | wxTE_RICH2);
    view->SetFont(ui::Font(ui::Type::Code));
    view->SetMargins(FromDIP(ui::inset), FromDIP(ui::inset));
    ui::Paint(view, ui::Surface::Content);
    box->Add(view, 1, wxEXPAND | wxBOTTOM, FromDIP(ui::inset));
    auto* close = ui::Button(&dialog, wxS("閉じる"), wxID_OK);
    close->SetDefault();
    box->Add(close, 0, wxALIGN_RIGHT);
    dialog.SetSizer(ui::Padded(&dialog, box));
    dialog.CentreOnParent();
    dialog.ShowModal();
}

void Editor::DiscoverVoices() {
    auto home = Installation();
    if (home.empty()) return;
    directory_ = home / "voices";
    dictionary_ = home / "dictionaries" / "open_jtalk_dic_utf_8-1.11";
    std::error_code ec;
    std::vector<fs::path> characters;
    for (fs::directory_iterator it(directory_, ec), end; !ec && it != end; it.increment(ec)) {
        std::error_code error;
        if (it->is_directory(error)) characters.push_back(it->path());
    }
    std::sort(characters.begin(), characters.end());
    for (const auto& character : characters) {
        for (const auto& style : nesora::styles::List(character)) ChooseVoice(style / "voice.json");
        const auto legacy = character / "voice.json";
        if (fs::is_regular_file(legacy, ec)) ChooseVoice(legacy);
    }
    if (!voices_.empty()) voice_->SetSelection(0);
    const auto yura = directory_ / "NesoraYura";
    const auto styles = nesora::styles::List(yura);
    if (!styles.empty()) ChooseVoice(styles.front() / "voice.json");
    else if (fs::is_regular_file(yura / "voice.json", ec)) ChooseVoice(yura / "voice.json");
}

void Editor::ChooseVoice(const fs::path& path) {
    auto it = std::find(voices_.begin(), voices_.end(), path);
    if (it == voices_.end()) {
        const auto folder = path.parent_path();
        auto label = Name(path.stem());
        if (path.filename() == "voice.json") {
            const bool nested = IsStyle(folder);
            label = FolderLabel(folder, nested);
            if (!nested) {
                try {
                    auto name = Json::parse(ReadFile(path)).value("name", std::string{});
                    if (!name.empty()) label = Text(name) + "  /  " + label;
                } catch (const std::exception&) {}
            }
        }
        voices_.push_back(path);
        voice_->Append(label);
        voice_->SetSelection(voices_.size() - 1);
    } else voice_->SetSelection(static_cast<int>(it - voices_.begin()));
}

void Editor::PickVoice() {
    wxFileDialog dialog(this, wxS("試聴する声を選ぶ"), Name(directory_), "voice.json",
                        "JSON (*.json)|*.json", wxFD_OPEN | wxFD_FILE_MUST_EXIST);
    if (dialog.ShowModal() != wxID_OK) return;
    const auto previous = voice_->GetSelection();
    ChooseVoice(Path(dialog.GetPath()));
    if (previous != voice_->GetSelection()) preview_->ClearWave();
    ContextChanged();
}

Editor::~Editor() {
    linkTimer_.Stop();
    timer_.Stop();
    CancelJob();
    StopAudio();
}

void Editor::ClearLegend() {
    readout_->SetLabel({});
    detail_->SetLabel({});
    keys_->ShowItems(false);
    graph_->GetParent()->Layout();
}

void Editor::PreviewFailed(const wxString& reason, bool listen) {
    preview_->SetRunning(false);
    ClearLegend();
    const auto problem = feedback::PreviewProblem(reason, listen, Name(path_));
    graph_->Clear(feedback::Wrap(graph_, problem.reason + "\n" + problem.action,
                                 std::max(FromDIP(320), graph_->GetClientSize().x - FromDIP(32))));
    if (listen) {
        previewFailureStatus_ = problem.Summary();
        feedback::Show(this, problem);
    } else {
        // A background refresh must never interrupt typing or replace a save notification.
        analysisError_ = reason;
        detail_->Hide();
        failure_->Show();
        failure_->GetParent()->Layout();
    }
}

bool Editor::UpdateLink() {
    const auto index = voice_->GetSelection();
    fs::path folder;
    if (preview_->share->IsChecked() && !path_.empty() && index != wxNOT_FOUND) {
        const auto& selected = voices_[index];
        std::error_code ec;
        if (fs::equivalent(path_.parent_path() / "voice.json", selected, ec))
            folder = path_.parent_path();
    }
    const auto previous = link_.Peer();
    auto exchange = [&] {
        return link_.Exchange(folder, folder.empty() ? std::string{} :
            Json{{"rules", doc_.Current()}, {"adjust", adjust_->IsChecked()}}.dump());
    };
    auto state = exchange();
    // Follow voice pitch while paired, unless the user chose a correction mode.
    if (!manualAdjust_ && adjust_->IsChecked() != !link_.Peer().empty()) {
        adjust_->SetValue(!link_.Peer().empty());
        state = exchange();
    }
    ShowLinkState(preview_->share, state);
    if (previous == link_.Peer()) return false;
    baseline_.clear();
    return true;
}

void Editor::ContextChanged() {
    UpdateLink();
    baseline_.clear();
    Schedule();
}

void Editor::CancelJob() {
    if (!job_) return;
    job_->Disconnect();
    nesora::preview::Cancel(job_);
    job_ = nullptr;
}

void Editor::Schedule() {
    CancelJob();
    StopAudio();
    preview_->ScheduleCheck();
    timer_.StartOnce(260);
    if (voice_->GetSelection() != wxNOT_FOUND)
        voice_->SetToolTip(Name(voices_[voice_->GetSelection()]));
    if (failure_->IsShown()) {
        failure_->Hide();
        detail_->Show();
        failure_->GetParent()->Layout();
        analysisError_.clear();
    }
    detail_->SetLabel(wxS("韻律を解析しています…"));
}

void Editor::StopAudio() {
    if (!preview_->stop->IsThisEnabled()) return;
    feedback::Stopped(this);
    playing_.Stop();
    graph_->Cursor(-1);
    preview_->SetRunning(false);
}

void Editor::Stop() {
    Schedule();
}

void Editor::Start(bool listen, bool saved) {
    timer_.Stop();
    CancelJob();
    // Auto-analysis can observe a new peer after the status timer has fired.
    // Refresh here, since the next link poll will see an unchanged snapshot.
    const bool linkChanged = UpdateLink();
    if (listen || linkChanged) preview_->CheckEnvironment();
    if (listen) {
        StopAudio();
        preview_->SetRunning(true);
        feedback::Synthesizing(this);
    }
    const auto index = voice_->GetSelection();
    auto text = preview_->input->GetValue();
    text.Trim().Trim(false);
    if (text.empty()) {
        graph_->Clear(wxS("試聴する文を入力してください。"));
        ClearLegend();
        preview_->SetRunning(false);
        return;
    }
    const auto voice = index == wxNOT_FOUND ? fs::path{} : voices_[index];
    Json request = {
        {"rules", saved ? doc_.Saved() : doc_.Current()}, {"text", text.utf8_string()},
        {"dictionary", dictionary_.u8string()}, {"voice", voice.u8string()},
        {"adjust", adjust_->IsChecked()}, {"sound", listen}, {"aques", preview_->mode->GetSelection() == 1}
    };
    if (!link_.Peer().empty()) request["voiceDraft"] = link_.Peer();
    if (listen && failure_->IsShown()) {
        analysisError_.clear();
        failure_->Hide();
        detail_->Show();
        failure_->GetParent()->Layout();
    }
    try {
        const nesora::makerui::PreviewSource source{voice_->GetStringSelection(),
            saved ? wxS("保存時の韻律") : wxS("現在の韻律"), text, !link_.Peer().empty()};
        job_ = PreviewJob::Start(request, [this, listen, saved, source](Result result) {
            Finished(std::move(result), listen, saved, source);
        });
    } catch (const std::exception& e) {
        PreviewFailed(Text(e.what()), listen);
    }
}

void Editor::Finished(Result result, bool listen, bool saved,
                      const nesora::makerui::PreviewSource& source) {
    job_ = nullptr;
    readout_->SetLabel({});
    if (!result.error.empty() || result.data.empty() || (listen && result.wave.empty())) {
        PreviewFailed(result.error.empty() ? wxString(wxS("本体から処理結果を取得できませんでした。")) : result.error, listen);
        return;
    }
    engineVersion_ = Text(result.data.at("engineVersion").get<std::string>());
    preview_->SetEngine(engineVersion_);
    if (!listen && !previewFailureStatus_.empty() && GetStatusBar()->GetStatusText() == previewFailureStatus_)
        feedback::Info(this, wxS("韻律の解析が完了しました。"));
    previewFailureStatus_.clear();
    if (saved || !doc_.Dirty()) baseline_ = result.data.at("f0").get<std::vector<double>>();
    bool overlay = !saved && doc_.Dirty() && !baseline_.empty();
    curveLabel_->SetLabelText(saved ? wxS("保存時") : wxS("編集中"));
    keys_->ShowItems(true);
    baselineKey_->Show(overlay);
    graph_->GetParent()->Layout();
    graph_->ShowResult(result.data, overlay ? baseline_ : std::vector<double>{});
    const auto seconds = result.data.at("frame_seconds").get<double>() * result.data.at("f0").size();
    detail_->SetLabel((saved ? wxString(wxS("保存時")) : wxString(wxS("現在の設定")))
                     + wxString::Format(wxS("    %.2f 秒"), seconds));
    if (listen) {
        if (!preview_->PlayWave(std::move(result.wave), source)) {
            preview_->SetRunning(false);
            feedback::PlaybackError(this, DocumentName());
        } else {
            feedback::Playing(this);
            playingSaved_ = saved;
            watch_.Start();
            playing_.Start(30);
        }
    }
}
