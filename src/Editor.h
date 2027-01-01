#pragma once
#include "Preview.h"
#include <wx/wx.h>
#include "MakerLink.h"
#include <wx/notebook.h>
#include <wx/stopwatch.h>
#include <memory>
#include <optional>

namespace nesora::makerui { class PreviewControls; struct PreviewSource; }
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
    bool Save(bool saveAs, bool expand = false);
    void LoadDocument(const fs::path& path, bool fresh);
    wxString DocumentName() const;
    void PickFile(bool folder);
    void PickVoice();
    void ShowJson();
    void ShowBackups(bool choose = false);
    bool SaveSettings();
    int defaultVoice_ = wxNOT_FOUND;
    fs::path defaultDictionary_;
    void DiscoverVoices();
    void ChooseVoice(const fs::path& filename);
    void Schedule();
    void CancelJob();
    void Start(bool listen, bool saved = false);
    void Stop();
    void Finished(Result result, bool listen, bool saved,
                  const nesora::makerui::PreviewSource& source);
    void PreviewFailed(const wxString& reason, bool listen);
    wxButton* failure_;
    wxString analysisError_, previewFailureStatus_;

    Document doc_;
    fs::path path_, directory_, dictionary_, failedOpen_;
    wxString fileLabel_;
    std::optional<std::string> source_;
    wxString engineVersion_;
    std::vector<fs::path> voices_;
    wxStaticText* modified_;
    wxStaticText *title_, *detail_, *readout_;
    wxNotebook* tabs_;
    std::vector<Knob*> knobs_;
    wxPanel* phonePage_;
    std::vector<wxButton*> phoneButtons_;
    wxStaticText* phoneHeading_;
    std::string selectedPhone_;
    Knob *length_, *effect_;
    nesora::makerui::PreviewControls* preview_;
    wxButton *undo_, *redo_;
    wxChoice* voice_;
    wxCheckBox* adjust_;
    MakerLink link_{MakerLink::Side::Prosody};
    wxTimer linkTimer_;
    bool manualAdjust_ = false;
    bool UpdateLink();
    Graph* graph_;
    wxTimer timer_, playing_;
    wxStopWatch watch_;
    std::vector<double> baseline_;
    void ClearLegend();
    wxBoxSizer* keys_;
    wxStaticText* curveLabel_;
    wxPanel* baselineKey_;
    bool playingSaved_ = false;
    void StopAudio();
    void ContextChanged();
    PreviewJob* job_ = nullptr;
};
