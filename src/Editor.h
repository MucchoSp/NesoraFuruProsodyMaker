#pragma once
#include "Preview.h"
#include <wx/wx.h>
#include "MakerLink.h"
#include <wx/notebook.h>
#include <wx/sound.h>
#include <wx/stopwatch.h>
#include <memory>

class Graph;
class Knob;

class Editor final : public wxFrame {
public:
    explicit Editor(const fs::path& initial);
    ~Editor() override;
    void Open(fs::path path);
private:
    void BuildMenus();
    void BuildControls(wxWindow* parent, wxSizer* layout);
    void SelectPhone(const std::string& phone);
    void Sync();
    void Edited();
    void History(bool redo);
    bool Confirm();
    bool Save(bool saveAs);
    void PickFile(bool folder);
    void PickVoice();
    void ShowJson();
    void DiscoverVoices();
    void ChooseVoice(const fs::path& filename);
    void Examples(wxButton* button);
    void Schedule();
    void Start(bool listen, bool saved = false);
    void Stop();
    void Finished(Result result, bool saved, unsigned generation);
    void Status(const wxString& text);

    Document doc_;
    fs::path path_, directory_, dictionary_;
    wxString fileLabel_;
    std::vector<fs::path> voices_;
    wxStaticText *title_, *detail_, *readout_;
    wxNotebook* tabs_;
    std::vector<Knob*> knobs_;
    wxPanel* phonePage_;
    std::vector<wxButton*> phoneButtons_;
    wxStaticText* phoneHeading_;
    Knob *length_, *effect_;
    wxString alternate_ = wxS("ア'メガ/フル、アシタモ/フル？");
    wxButton *undo_, *redo_, *play_, *compare_, *stop_;
    wxChoice *mode_, *voice_;
    wxTextCtrl* input_;
    wxCheckBox *adjust_, *share_;
    MakerLink link_{MakerLink::Side::Prosody};
    wxTimer linkTimer_;
    bool manualAdjust_ = false;
    bool UpdateLink();
    Graph* graph_;
    wxTimer timer_, playing_;
    wxStopWatch watch_;
    std::vector<double> baseline_;
    wxStaticText* baselineLabel_;
    bool playingSaved_ = false;
    void StopAudio();
    void ContextChanged();
    PreviewJob* job_ = nullptr;
    unsigned generation_ = 0;
    bool pending_ = false, pendingAudio_ = false, pendingSaved_ = false;
    std::string wave_;
    std::unique_ptr<wxSound> sound_;
};
