#pragma once
#include "Rules.h"
#include <functional>
#include <wx/process.h>

inline wxString Text(const std::string& s) { return wxString::FromUTF8(s); }
inline fs::path Path(const wxString& s) { return fs::u8path(s.utf8_string()); }
inline wxString Name(const fs::path& p) { return Text(p.u8string()); }

fs::path Installation();
int RunPreview(const fs::path& request);

struct Result {
    Json data;
    std::string wave;
    wxString error;
};

// Only one request runs at a time. A child process owns all native engine state.
class PreviewJob final : public wxProcess {
public:
    using Callback = std::function<void(Result)>;
    static PreviewJob* Start(const Json& request, Callback done);
    void Disconnect() { done_ = {}; }
    ~PreviewJob() override;
private:
    fs::path file_;
    Callback done_;
    void OnTerminate(int pid, int status) override;
};
