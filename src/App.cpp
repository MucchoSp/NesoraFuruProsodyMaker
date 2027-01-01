#include "Editor.h"

class ProsodyApp final : public wxApp {
    bool OnInit() override {
        SetAppName("NesoraFuruProsodyMaker");
#ifdef _WIN32
        if (argc == 3 && wxString(argv[1]) == "--preview-memory") {
            result_ = RunMemoryPreview(argv[2]);
            return true;
        }
#endif
        if (argc == 3 && wxString(argv[1]) == "--preview") {
            result_ = RunPreview(Path(argv[2]));
        } else {
            auto* editor = new Editor(argc == 2 ? Path(argv[1]) : fs::path{});
            editor->Show();
        }
        return true;
    }
    int OnRun() override { return result_ >= 0 ? result_ : wxApp::OnRun(); }
    int result_ = -1;
};

wxIMPLEMENT_APP(ProsodyApp);
