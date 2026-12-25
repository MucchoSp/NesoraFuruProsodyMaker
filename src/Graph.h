#pragma once
#include "Rules.h"
#include <wx/panel.h>
#include <functional>

class Graph final : public wxPanel {
public:
    explicit Graph(wxWindow* parent);
    void ShowResult(const Json& result, const std::vector<double>& saved);
    void Cursor(double seconds) { playTime_ = seconds; Refresh(false); }
    void Clear(const wxString& message);
    std::function<void(const std::string&)> select;
    std::function<void(const wxString&)> inspect;
private:
    struct Segment {
        std::string text;
        size_t begin, end;
        bool accent = false;
    };
    void Paint(wxPaintEvent&);
    double X(double frame) const;
    size_t FrameAt(int x) const;
    const Segment* Hit(int x) const;

    std::vector<double> hz_, reference_;
    double playTime_ = -1;
    std::vector<Segment> moras_, phones_;
    wxString message_ = wxS("解析しています…");
    double interval_ = 0;
    int hover_ = -1;
};
