#include <NesoraStyle.h>
#include "Editor.h"
#include "Graph.h"
#include <wx/dcbuffer.h>
#include <wx/choicdlg.h>
#include <wx/display.h>
#include <wx/filename.h>
#include <wx/file.h>
#include <wx/statline.h>
#include <algorithm>
#include <cmath>

namespace {
const wxColour ink("#1C314B"), muted("#5A6F89"), accent("#155EC2"), paper("#F1F5FA");
enum { Folder = wxID_HIGHEST+1, Reset, ExpandRules, JsonView, Voice, Dictionary, Play, Compare, StopSound };
const wxString title = wxS("音諳ふる　韻律制作器");

wxString StyleLabel(const fs::path& folder) {
    return Text(nesora::styles::Label(nesora::styles::Metadata(folder / "voice.json"), folder));
}

wxString FolderLabel(const fs::path& folder, bool nested) {
    const auto character = folder.parent_path().parent_path();
    if (!nested) return Name(folder.filename());
    auto name = Name(character.filename());
    try {
        const auto profile = Json::parse(ReadFile(character / "profile.json"));
        const auto label = profile.value("name", std::string{});
        if (!label.empty()) name = Text(label);
    } catch (const std::exception&) {}
    return name + "  /  " + StyleLabel(folder);
}

bool IsStyle(const fs::path& dir) {
    const auto container = dir.parent_path();
    return container.filename() == "voices" && container.parent_path().parent_path().filename() == "voices";
}

wxString Number(double n) {
    return wxString::FromDouble(n, -1);
}

wxStaticText* Label(wxWindow* parent, const wxString& value, bool bold = false) {
    auto* label = new wxStaticText(parent, wxID_ANY, value, wxDefaultPosition, wxDefaultSize,
                                    wxST_NO_AUTORESIZE | wxST_ELLIPSIZE_END);
    if (bold) label->SetFont(parent->GetFont().Bold());
    label->SetForegroundColour(bold ? ink : muted);
    return label;
}

wxButton* Button(wxWindow* parent, const wxString& text, std::function<void()> action, int width = 78) {
    auto* b = new wxButton(parent, wxID_ANY, text, wxDefaultPosition, parent->FromDIP(wxSize(width, 30)));
    b->Bind(wxEVT_BUTTON, [action](wxCommandEvent&) { action(); });
    return b;
}
}

class Knob final : public wxPanel {
public:
    Knob(wxWindow* parent, Document& doc, const Field& field, std::function<void()> changed)
        : wxPanel(parent), doc_(doc), changed_(std::move(changed)) {
        SetBackgroundColour(*wxWHITE);
        auto* layout = new wxBoxSizer(wxVERTICAL);
        auto* head = new wxBoxSizer(wxHORIZONTAL);
        label_ = Label(this, {}, true);
        head->Add(label_, 1, wxALIGN_CENTER_VERTICAL | wxRIGHT, FromDIP(4));
        reset_ = Button(this, wxS("初期値"), [this] {
            doc_.Change(field_, field_.Default(), false);
            UpdateValue();
            changed_();
        }, 60);
        head->Add(reset_, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, FromDIP(6));
        value_ = new wxTextCtrl(this, wxID_ANY, {}, wxDefaultPosition, FromDIP(wxSize(76, 27)),
                                wxTE_RIGHT | wxTE_PROCESS_ENTER);
        head->Add(value_, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, FromDIP(6));
        unit_ = Label(this, {});
        unit_->SetMinSize(FromDIP(wxSize(52, -1)));
        head->Add(unit_, 0, wxALIGN_CENTER_VERTICAL);
        layout->Add(head, 0, wxEXPAND);
        slider_ = new wxSlider(this, wxID_ANY, 0, 0, 100);
        layout->Add(slider_, 0, wxEXPAND | wxTOP, FromDIP(2));
        help_ = Label(this, {});
        help_->SetMinSize(FromDIP(wxSize(10, 19)));
        layout->Add(help_, 0, wxEXPAND);
        SetMinSize(FromDIP(wxSize(320, 78)));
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
                value_->SetBackgroundColour(wxColour("#FFE1DA"));
                help_->SetLabel(wxS("入力範囲　") + Number(field_.min) + wxS(" ～ ") + Number(field_.max));
                value_->Refresh();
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
        value_->SetBackgroundColour(*wxWHITE);
        value_->Refresh();
        help_->SetLabel(Text(field_.help));
        label_->SetForegroundColour(v == field_.Default() ? ink : accent);
        label_->Refresh();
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
    tabs_ = new wxNotebook(parent, wxID_ANY);
    auto changed = [this] { Edited(); };
    for (const auto& section : Sections()) {
        auto* page = new wxPanel(tabs_);
        page->SetBackgroundColour(*wxWHITE);
        auto* outer = new wxBoxSizer(wxVERTICAL);
        auto* grid = new wxGridSizer(2, FromDIP(9), FromDIP(36));
        for (const auto& field : section.fields) {
            auto* knob = new Knob(page, doc_, field, changed);
            grid->Add(knob, 1, wxEXPAND);
            knobs_.push_back(knob);
        }
        outer->Add(grid, 0, wxEXPAND | wxALL, FromDIP(15));
        page->SetSizer(outer);
        tabs_->AddPage(page, Text(section.title));
    }

    phonePage_ = new wxPanel(tabs_);
    phonePage_->SetBackgroundColour(*wxWHITE);
    auto* row = new wxBoxSizer(wxHORIZONTAL);
    auto* left = new wxBoxSizer(wxVERTICAL);
    left->Add(Label(phonePage_, wxS("音素を選択　　大文字の母音は無声化"), true), 0, wxEXPAND | wxBOTTOM, FromDIP(8));
    auto* vowels = new wxGridSizer(6, FromDIP(4), FromDIP(4));
    auto* consonants = new wxGridSizer(8, FromDIP(4), FromDIP(4));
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
    left->Add(vowels, 0, wxEXPAND | wxBOTTOM, FromDIP(9));
    left->Add(consonants, 0, wxEXPAND);
    row->Add(left, 1, wxEXPAND | wxALL, FromDIP(15));
    auto* right = new wxBoxSizer(wxVERTICAL);
    phoneHeading_ = Label(phonePage_, {}, true);
    right->Add(phoneHeading_, 0, wxEXPAND | wxBOTTOM, FromDIP(14));
    const auto initial = PhoneFields("k");
    length_ = new Knob(phonePage_, doc_, initial.front(), changed);
    effect_ = new Knob(phonePage_, doc_, initial.back(), changed);
    knobs_.push_back(length_);
    knobs_.push_back(effect_);
    right->Add(length_, 0, wxEXPAND | wxBOTTOM, FromDIP(14));
    right->Add(effect_, 0, wxEXPAND);
    row->Add(right, 1, wxEXPAND | wxALL, FromDIP(15));
    phonePage_->SetSizer(row);
    tabs_->AddPage(phonePage_, wxS("音素別"));
    layout->Add(tabs_, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, FromDIP(14));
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
    auto fields = PhoneFields(phone);
    length_->SetField(fields.front());
    if (fields.size() > 1) effect_->SetField(fields.back());
    effect_->Show(fields.size() > 1);
    phoneHeading_->SetLabel(wxS("音素　/ ") + Text(phone) + " /");
    for (auto* b : phoneButtons_) {
        const bool selected = b->GetLabel() == Text(phone);
        b->SetBackgroundColour(selected ? wxColour("#D6E8FF") : wxNullColour);
        b->SetForegroundColour(selected ? accent : ink);
        b->Refresh();
    }
    tabs_->SetSelection(tabs_->GetPageCount() - 1);
    phonePage_->Layout();
    length_->Layout();
    effect_->Layout();
    phonePage_->Refresh();
}

Editor::Editor(const fs::path& initial) : wxFrame(nullptr, wxID_ANY, title), linkTimer_(this), timer_(this), playing_(this) {
    BuildMenus();
    auto* parent = new wxScrolledWindow(this, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxVSCROLL | wxTAB_TRAVERSAL);
    parent->SetBackgroundColour(paper);
    auto* layout = new wxBoxSizer(wxVERTICAL);
    auto* header = new wxBoxSizer(wxHORIZONTAL);
    title_ = Label(parent, wxS("新しい韻律"), true);
    title_->SetFont(GetFont().Larger().Larger().Bold());
    title_->SetMinSize(FromDIP(wxSize(180, 29)));
    header->Add(title_, 1, wxALIGN_CENTER_VERTICAL | wxRIGHT, FromDIP(8));
    auto tool = [&](const wxString& name, auto action, int w = 82) {
        auto* b = Button(parent, name, action, w);
        header->Add(b, 0, wxLEFT | wxALIGN_CENTER_VERTICAL, FromDIP(6));
        return b;
    };
    undo_ = tool(wxS("元に戻す"), [this] { History(false); });
    redo_ = tool(wxS("やり直す"), [this] { History(true); });
    header->AddSpacer(FromDIP(10));
    tool(wxS("開く…"), [this] { PickFile(false); });
    tool(wxS("保存"), [this] { Save(false); });
    tool(wxS("JSON 表示"), [this] { ShowJson(); }, 98);
    layout->Add(header, 0, wxEXPAND | wxALL, FromDIP(14));

    auto* preview = new wxPanel(parent);
    preview->SetBackgroundColour(*wxWHITE);
    auto* box = new wxBoxSizer(wxVERTICAL);
    auto* top = new wxBoxSizer(wxHORIZONTAL);
    auto gap = FromDIP(8);
    auto add = [&](wxWindow* w, int stretch = 0) { top->Add(w, stretch, wxALIGN_CENTER_VERTICAL | wxRIGHT, gap); };
    add(Label(preview, wxS("試聴"), true));
    voice_ = new wxChoice(preview, wxID_ANY, wxDefaultPosition, FromDIP(wxSize(226, -1)));
    voice_->SetName(wxS("試聴する声"));
    add(voice_);
    add(Button(preview, wxS("声を選ぶ…"), [this] { PickVoice(); }, 94));
    adjust_ = new wxCheckBox(preview, wxID_ANY, wxS("声の音程補正"));
    adjust_->SetToolTip(wxS("voice.json の matchVoiceF0 と intonationScale をグラフと試聴に適用します。"));
    add(adjust_);
    top->AddStretchSpacer();
    compare_ = Button(preview, wxS("保存時と比較"), [this] { Start(true, true); }, 116);
    compare_->SetToolTip(wxS("最後に保存した設定で同じ文を再生します。新規作成時は初期値です。"));
    add(compare_);
    play_ = Button(preview, wxS("▶  読み上げ"), [this] { Start(true); }, 118);
    play_->SetBackgroundColour(wxColour("#155EC2"));
    play_->SetForegroundColour(*wxWHITE);
    play_->SetFont(GetFont().Bold());
    add(play_);
    stop_ = Button(preview, wxS("停止"), [this] { Stop(); }, 62);
    stop_->Disable();
    top->Add(stop_, 0, wxALIGN_CENTER_VERTICAL);
    box->Add(top, 0, wxEXPAND | wxALL, FromDIP(12));
    auto* row = new wxBoxSizer(wxHORIZONTAL);
    mode_ = new wxChoice(preview, wxID_ANY);
    mode_->Append(wxS("通常文"));
    mode_->Append(wxS("AquesTalk 記法"));
    mode_->SetSelection(0);
    mode_->SetName(wxS("入力形式"));
    row->Add(mode_, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, gap);
    input_ = new wxTextCtrl(preview, wxID_ANY, wxS("今日は晴れです、明日も晴れますか？"),
                            wxDefaultPosition, FromDIP(wxSize(-1, 30)), wxTE_PROCESS_ENTER);
    input_->SetName(wxS("試聴文"));
    row->Add(input_, 1, wxALIGN_CENTER_VERTICAL | wxRIGHT, gap);
    auto* examples = new wxButton(preview, wxID_ANY, wxS("例文 ▾"), wxDefaultPosition, FromDIP(wxSize(82, 30)));
    examples->Bind(wxEVT_BUTTON, [this, examples](wxCommandEvent&) { Examples(examples); });
    row->Add(examples, 0, wxALIGN_CENTER_VERTICAL);
    share_ = new wxCheckBox(preview, wxID_ANY, wxS("制作器と連携"), wxDefaultPosition, FromDIP(wxSize(190, -1)));
    share_->SetToolTip(wxS("声制作器で同じ話し方を開くと、保存前の声と韻律を両方で試聴できます。"));
#ifdef __WXMSW__
    share_->SetValue(true);
#else
    share_->Disable();
#endif
    row->Add(share_, 0, wxALIGN_CENTER_VERTICAL | wxLEFT, gap);
    box->Add(row, 0, wxEXPAND | wxLEFT | wxRIGHT, FromDIP(12));
    auto* legend = new wxBoxSizer(wxHORIZONTAL);
    legend->Add(Label(preview, wxS("基本周波数  F0  (Hz)"), true), 0, wxALIGN_CENTER_VERTICAL);
    auto* nucleus = Label(preview, wxS("■ アクセント核"));
    nucleus->SetForegroundColour(wxColour("#B15A19"));
    legend->Add(nucleus, 0, wxLEFT | wxALIGN_CENTER_VERTICAL, FromDIP(18));
    baselineLabel_ = Label(preview, wxS("┄ 保存時"));
    baselineLabel_->SetMinSize(FromDIP(wxSize(68,-1)));
    legend->Add(baselineLabel_, 0, wxLEFT | wxALIGN_CENTER_VERTICAL, FromDIP(12));
    baselineLabel_->SetLabel({});
    readout_ = Label(preview, {});
    legend->Add(readout_, 1, wxLEFT | wxALIGN_CENTER_VERTICAL, FromDIP(20));
    detail_ = Label(preview, wxS("　"));
    detail_->SetMinSize(FromDIP(wxSize(196, -1)));
    legend->Add(detail_, 0, wxALIGN_CENTER_VERTICAL);
    box->Add(legend, 0, wxEXPAND | wxLEFT | wxRIGHT | wxTOP, FromDIP(14));
    graph_ = new Graph(preview);
    graph_->select = [this](const std::string& p) { SelectPhone(p); };
    graph_->inspect = [this](const wxString& s) { readout_->SetLabel(s); };
    box->Add(graph_, 1, wxEXPAND | wxBOTTOM, FromDIP(3));
    preview->SetSizer(box);
    layout->Add(preview, 1, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, FromDIP(14));
    BuildControls(parent, layout);
    parent->SetSizer(layout);
    parent->SetScrollRate(0, FromDIP(16));
    CreateStatusBar();
    DiscoverVoices();
    Bind(wxEVT_TIMER, [this](wxTimerEvent&) { Start(false); }, timer_.GetId());
    Bind(wxEVT_TIMER, [this](wxTimerEvent&) {
        const auto seconds = watch_.Time() / 1000.;
        if (wave_.size() <= 44 + seconds * 96000.) {
            playing_.Stop();
            graph_->Cursor(-1);
            stop_->Disable();
            if (playingSaved_) Schedule();
        } else graph_->Cursor(seconds);
    }, playing_.GetId());
    input_->Bind(wxEVT_TEXT, [this](wxCommandEvent&) { ContextChanged(); });
    input_->Bind(wxEVT_TEXT_ENTER, [this](wxCommandEvent&) { Start(true); });
    voice_->Bind(wxEVT_CHOICE, [this](wxCommandEvent&) { ContextChanged(); });
    adjust_->Bind(wxEVT_CHECKBOX, [this](wxCommandEvent&) { manualAdjust_ = true; ContextChanged(); });
    share_->Bind(wxEVT_CHECKBOX, [this](wxCommandEvent&) { ContextChanged(); });
    Bind(wxEVT_TIMER, [this](wxTimerEvent&) {
        if (UpdateLink()) {
            baseline_.clear();
            Schedule();
        }
    }, linkTimer_.GetId());
    mode_->Bind(wxEVT_CHOICE, [this](wxCommandEvent&) {
        const auto last = input_->GetValue();
        input_->SetValue(alternate_);
        alternate_ = last;
    });
    Bind(wxEVT_CLOSE_WINDOW, [this](wxCloseEvent& e) {
        if (e.CanVeto() && !Confirm()) e.Veto();
        else e.Skip();
    });
    const auto minimum = layout->GetMinSize();
    SetMinClientSize(FromDIP(wxSize(890, 530)));
    const auto area = wxGetClientDisplayRect();
    SetClientSize(std::min(FromDIP(1080), area.width - FromDIP(30)),
                  std::min(std::max(FromDIP(760), minimum.y + FromDIP(42)), area.height - FromDIP(92)));
    Centre();
    Sync();
    if (!initial.empty()) Open(initial);
    linkTimer_.Start(180);
}

void Editor::BuildMenus() {
    auto* menus = new wxMenuBar;
    auto* file = new wxMenu;
    file->Append(wxID_NEW, wxS("新規作成\tCtrl+N"));
    file->Append(wxID_OPEN, wxS("韻律を開く…\tCtrl+O"));
    file->Append(Folder, wxS("声のフォルダーを開く…\tCtrl+Shift+O"));
    file->AppendSeparator();
    file->Append(wxID_SAVE, wxS("保存\tCtrl+S"));
    file->Append(ExpandRules, wxS("全パラメーターを展開して保存…"));
    file->Append(wxID_SAVEAS, wxS("名前を付けて保存…\tCtrl+Shift+S"));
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
    auto* listen = new wxMenu;
    listen->Append(Play, wxS("読み上げ\tF5"));
    listen->Append(Compare, wxS("保存時の設定で読み上げ\tShift+F5"));
    listen->Append(StopSound, wxS("停止\tEsc"));
    listen->AppendSeparator();
    listen->Append(Voice, wxS("試聴する声を選ぶ…"));
    listen->Append(Dictionary, wxS("Open JTalk の辞書を選ぶ…"));
    menus->Append(listen, wxS("試聴(&P)"));
    SetMenuBar(menus);
    Bind(wxEVT_MENU, [this](wxCommandEvent& e) {
        switch (e.GetId()) {
        case wxID_NEW:
            if (Confirm()) {
                path_.clear();
                fileLabel_.clear();
                baseline_.clear();
                doc_.Load(Defaults());
                Sync();
            }
            break;
        case wxID_OPEN: PickFile(false); break;
        case Folder: PickFile(true); break;
        case wxID_SAVE: Save(false); break;
        case ExpandRules:
            if (wxMessageBox(wxS("省略した項目を現在の初期値で補い、全項目を保存しますか？"),
                             title, wxYES_NO | wxNO_DEFAULT | wxICON_QUESTION, this) == wxYES) {
                auto before = doc_;
                doc_.Expand();
                if (!Save(false)) doc_ = std::move(before);
                Sync();
            }
            break;
        case wxID_SAVEAS: Save(true); break;
        case wxID_EXIT: Close(); break;
        case wxID_UNDO: History(false); break;
        case wxID_REDO: History(true); break;
        case Reset: doc_.ResetAll(); Sync(); break;
        case JsonView: ShowJson(); break;
        case Play: Start(true); break;
        case Compare: Start(true, true); break;
        case StopSound: Stop(); break;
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

void Editor::Edited() {
    const auto name = path_.empty() ? wxString(wxS("新しい韻律")) :
        fileLabel_;
    title_->SetLabel((doc_.Dirty() ? wxString(wxS("●  ")) : wxString()) + name);
    title_->SetToolTip(Name(path_));
    SetTitle((doc_.Dirty() ? "* " : "") + name + wxS("  —  ") + title);
    undo_->Enable(doc_.CanUndo());
    redo_->Enable(doc_.CanRedo());
    compare_->Enable(doc_.Dirty());
    GetMenuBar()->Enable(wxID_UNDO, doc_.CanUndo());
    GetMenuBar()->Enable(wxID_REDO, doc_.CanRedo());
    GetMenuBar()->Enable(Compare, doc_.Dirty());
    if (UpdateLink()) baseline_.clear();
    Schedule();
}

void Editor::History(bool redo) {
    if (input_->HasFocus()) {
        if (redo) input_->Redo(); else input_->Undo();
        return;
    }
    if (redo) doc_.Redo(); else doc_.Undo();
    Sync();
}

bool Editor::Confirm() {
    if (!doc_.Dirty()) return true;
    auto result = wxMessageBox(wxS("編集中の韻律を保存しますか？"), title,
                               wxYES_NO | wxCANCEL | wxICON_QUESTION, this);
    return result == wxNO || (result == wxYES && Save(false));
}

bool Editor::Save(bool saveAs) {
    try {
        auto path = path_;
        if (saveAs || path.empty()) {
            wxFileDialog dialog(this, wxS("韻律を保存"), Name(directory_),
                                path.empty() ? wxString("prosody.json") : Name(path.filename()),
                                "JSON (*.json)|*.json", wxFD_SAVE | wxFD_OVERWRITE_PROMPT);
            if (dialog.ShowModal() != wxID_OK) return false;
            path = Path(dialog.GetPath());
        } else if (fs::exists(path)) {
            bool unchanged = false;
            try { unchanged = ReadRules(path) == doc_.Saved(); } catch (const std::exception&) {}
            if (!unchanged && wxMessageBox(wxS("外部でファイルが変更されています。上書きしますか？"),
                title, wxYES_NO | wxNO_DEFAULT | wxICON_WARNING, this) != wxYES) return false;
        }
        const auto name = Name(path.filename()).Lower();
        if (name == "voice.json" || name == "profile.json")
            throw std::runtime_error("声やプロフィールを上書きできません。prosody.json など別の名前を指定してください。");
        ::Validate(doc_.Current());
        auto bytes = doc_.Current().dump(2) + "\n";
        wxTempFile safe(Name(path));
        if (!safe.IsOpened() || !safe.Write(bytes.data(), bytes.size()) || !safe.Commit())
            throw std::runtime_error("ファイルを保存できません。保存先を確認してください。");
        path_ = path;
        directory_ = path.parent_path();
        fileLabel_ = FolderLabel(directory_, IsStyle(directory_)) + "  /  " + Name(path.filename());
        doc_.MarkSaved();
        baseline_.clear();
        Edited();
        Status(wxS("保存しました　") + Name(path));
        return true;
    } catch (const std::exception& e) {
        wxMessageBox(Text(e.what()), wxS("保存できませんでした"), wxOK | wxICON_ERROR, this);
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
        const bool fresh = folder && !fs::exists(path);
        if (fresh && !fs::is_regular_file(path.parent_path() / "voice.json"))
            throw std::runtime_error("voice.json または prosody.json のあるフォルダーを選択してください。");
        if (!Confirm()) return;
        auto settings = fresh ? Defaults() : ReadRules(path);
        doc_.Load(std::move(settings));
        baseline_.clear();
        path_ = path;
        directory_ = path.parent_path();
        fileLabel_ = FolderLabel(directory_, IsStyle(directory_)) + "  /  " + Name(path.filename());
        auto voice = directory_ / "voice.json";
        if (fresh) fileLabel_ += wxS(" （新規）");
        if (fs::is_regular_file(voice)) ChooseVoice(voice);
        Sync();
    } catch (const std::exception& e) {
        wxMessageBox(Text(e.what()), wxS("韻律を開けませんでした"), wxOK | wxICON_ERROR, this);
    }
}

void Editor::ShowJson() {
    wxDialog dialog(this, wxID_ANY, wxS("保存する JSON"), wxDefaultPosition, FromDIP(wxSize(620, 580)),
                    wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER);
    auto* box = new wxBoxSizer(wxVERTICAL);
    auto* view = new wxTextCtrl(&dialog, wxID_ANY, Text(doc_.Current().dump(2)),
        wxDefaultPosition, wxDefaultSize, wxTE_MULTILINE | wxTE_READONLY | wxHSCROLL | wxTE_RICH2);
    view->SetFont(wxFontInfo(10).Family(wxFONTFAMILY_TELETYPE));
    box->Add(view, 1, wxEXPAND | wxALL, FromDIP(12));
    box->Add(dialog.CreateButtonSizer(wxOK), 0, wxALIGN_RIGHT | wxBOTTOM | wxRIGHT, FromDIP(12));
    dialog.SetSizer(box);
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
    ChooseVoice(Path(dialog.GetPath()));
    ContextChanged();
}

void Editor::Examples(wxButton* button) {
    struct Example { wxString name, text; bool aques; };
    std::vector<Example> examples = {
        {wxS("平叙文"), wxS("明日は雨。"), false},
        {wxS("疑問文"), wxS("明日は雨？"), false},
        {wxS("自然下降と休止"), wxS("朝の光が窓から差し込んで、部屋が明るくなりました。"), false},
        {wxS("アクセント核"), wxS("ハ'シガ、ハシ'ガ、ハシガ。"), true},
        {wxS("ダウンステップ"), wxS("ア'メガ/ア'メガ/ア'メガ、ア'メガ。"), true},
        {wxS("長音・促音・撥音"), wxS("ガッコー、ホントー？"), true},
        {wxS("マイクロプロソディ"), wxS("カガカガ/タダタダ、キギキギ/タンタン。"), true},
    };
    if (voice_->GetSelection() != wxNOT_FOUND) {
        const auto data = nesora::styles::Metadata(voices_.at(voice_->GetSelection()));
        if (data.contains("sampleText")) {
            for (bool kana : {false, true}) {
                const auto value = nesora::styles::Text(data.at("sampleText"), kana ? "aques" : "text");
                if (!value.empty()) examples.push_back({kana ? wxS("声の試聴文（記法）") : wxS("声の試聴文"), Text(value), kana});
            }
        }
    }
    wxMenu menu;
    int i = 0;
    for (const auto& example : examples) menu.Append(1000 + i++, example.name);
    int index = button->GetPopupMenuSelectionFromUser(menu, wxPoint(0, button->GetSize().y)) - 1000;
    if (index < 0 || index >= i) return;
    auto& example = examples[index];
    if (mode_->GetSelection() != int(example.aques)) alternate_ = input_->GetValue();
    mode_->SetSelection(example.aques ? 1 : 0);
    input_->SetValue(example.text);
}

Editor::~Editor() {
    linkTimer_.Stop();
    timer_.Stop();
    if (job_) job_->Disconnect();
    wxSound::Stop();
}

void Editor::Status(const wxString& text) {
    SetStatusText(text);
    GetStatusBar()->SetToolTip(text);
}

bool Editor::UpdateLink() {
    const auto index = voice_->GetSelection();
    fs::path folder;
    if (share_->IsChecked() && !path_.empty() && index != wxNOT_FOUND) {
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
    ShowLinkState(share_, state);
    return previous != link_.Peer();
}

void Editor::ContextChanged() {
    UpdateLink();
    baseline_.clear();
    Schedule();
}

void Editor::Schedule() {
    StopAudio();
    ++generation_;
    pending_ = false;
    timer_.StartOnce(260);
    play_->Enable(!input_->IsEmpty());
    if (voice_->GetSelection() != wxNOT_FOUND)
        voice_->SetToolTip(Name(voices_[voice_->GetSelection()]));
    detail_->SetLabel(wxS("更新中…"));
}

void Editor::StopAudio() {
    if (!sound_ && !stop_->IsEnabled()) return;
    playing_.Stop();
    graph_->Cursor(-1);
    wxSound::Stop();
    sound_.reset();
    wave_.clear();
    stop_->Disable();
}

void Editor::Stop() {
    Schedule();
}

void Editor::Start(bool listen, bool saved) {
    timer_.Stop();
    if (UpdateLink()) baseline_.clear();
    if (listen) {
        StopAudio();
        ++generation_;
        stop_->Enable();
    }
    if (job_) {
        pending_ = true;
        pendingAudio_ = listen;
        pendingSaved_ = saved;
        return;
    }
    pending_ = false;
    const auto index = voice_->GetSelection();
    auto text = input_->GetValue();
    text.Trim().Trim(false);
    if (text.empty()) {
        graph_->Clear(wxS("試聴する文を入力してください。"));
        detail_->SetLabel({});
        Status({});
        stop_->Disable();
        baselineLabel_->SetLabel({});
        return;
    }
    const auto voice = index == wxNOT_FOUND ? fs::path{} : voices_[index];
    Json request = {
        {"rules", saved ? doc_.Saved() : doc_.Current()}, {"text", text.utf8_string()},
        {"dictionary", dictionary_.u8string()}, {"voice", voice.u8string()},
        {"adjust", adjust_->IsChecked()}, {"sound", listen}, {"aques", mode_->GetSelection() == 1}
    };
    if (!link_.Peer().empty()) request["voiceDraft"] = link_.Peer();
    Status(listen ? wxS("合成しています…") : wxS("韻律を解析しています…"));
    try {
        job_ = PreviewJob::Start(request, [this, saved, id = generation_](Result result) {
            Finished(std::move(result), saved, id);
        });
    } catch (const std::exception& e) {
        Status(Text(e.what()));
        graph_->Clear(wxS("解析できませんでした。"));
        detail_->SetLabel({});
        stop_->Disable();
    }
}

void Editor::Finished(Result result, bool saved, unsigned generation) {
    job_ = nullptr;
    if (pending_) {
        Start(pendingAudio_, pendingSaved_);
        return;
    }
    if (generation != generation_) return;
    readout_->SetLabel({});
    baselineLabel_->SetLabel({});
    if (!result.error.empty() || result.data.empty()) {
        Status(result.error);
        graph_->Clear(wxS("解析できませんでした。画面下のメッセージを確認してください。"));
        detail_->SetLabel({});
        stop_->Disable();
        return;
    }
    if (saved || !doc_.Dirty()) baseline_ = result.data.at("f0").get<std::vector<double>>();
    bool overlay = !saved && doc_.Dirty() && !baseline_.empty();
    baselineLabel_->SetLabel(overlay ? wxS("┄ 保存時") : wxS(""));
    graph_->ShowResult(result.data, overlay ? baseline_ : std::vector<double>{});
    const auto seconds = result.data.at("frame_seconds").get<double>() * result.data.at("f0").size();
    detail_->SetLabel((saved ? wxString(wxS("保存時")) : wxString(wxS("現在の設定")))
                     + wxString::Format(wxS("    %.2f 秒"), seconds));
    Status(wxS("グラフにマウスを重ねると長さと音程を表示します。クリックで音素を編集できます。"));
    if (!result.wave.empty()) {
        sound_.reset();
        wave_ = std::move(result.wave);
        sound_ = std::make_unique<wxSound>(wave_.size(), wave_.data());
        if (!sound_->IsOk() || !sound_->Play(wxSOUND_ASYNC)) {
            Status(wxS("音声を再生できません。出力デバイスを確認してください。"));
            stop_->Disable();
        } else {
            playingSaved_ = saved;
            watch_.Start();
            playing_.Start(30);
        }
    }
}
