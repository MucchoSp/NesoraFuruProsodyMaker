#include "Graph.h"
#include <NesoraTheme.h>
#include <wx/dcbuffer.h>
#include <wx/graphics.h>
#include <algorithm>
#include <cmath>
#include <memory>

namespace ui = nesora::theme;
namespace {
wxString Seconds(double time) { return wxString::Format("%.2f s", time); }
}

Graph::Graph(wxWindow* parent) : wxPanel(parent) {
    SetFont(ui::Font(ui::Type::Note));
    ui::Paint(this, ui::Surface::Content);
    SetBackgroundStyle(wxBG_STYLE_PAINT);
    SetMinSize(FromDIP(wxSize(420, 165)));
    SetName(wxS("基本周波数とモーラ・音素の時間軸"));
    Bind(wxEVT_PAINT, &Graph::Paint, this);
    Bind(wxEVT_SIZE, [this](wxSizeEvent& e) { Refresh(); e.Skip(); });
    Bind(wxEVT_MOTION, [this](wxMouseEvent& e) {
        auto p = Hit(e.GetX());
        hover_ = p ? e.GetX() : -1;
        SetCursor(p && p->text != "sil" && p->text != "pau" ? wxCURSOR_HAND : wxCURSOR_ARROW);
        wxString info;
        if (p) {
            auto frame = FrameAt(hover_);
            info = Seconds(frame * interval_) + "    " + wxString::FromUTF8(p->text)
                + wxString::Format("   %.0f ms     ", (p->end - p->begin) * interval_ * 1000);
            info += hz_[frame] > 0 ? wxString::Format("%.1f Hz", hz_[frame]) : wxString(wxS("無声"));
        }
        if (inspect) inspect(info);
        Refresh(false);
    });
    Bind(wxEVT_LEAVE_WINDOW, [this](wxMouseEvent&) {
        hover_ = -1;
        if (inspect) inspect({});
        Refresh(false);
    });
    Bind(wxEVT_LEFT_DOWN, [this](wxMouseEvent& e) {
        if (const auto* phone = Hit(e.GetX()); phone && select) select(phone->text);
    });
}

void Graph::Clear(const wxString& message) {
    message_ = message;
    hz_.clear();
    reference_.clear();
    moras_.clear();
    phones_.clear();
    hover_ = -1;
    Refresh();
}

void Graph::ShowResult(const Json& result, const std::vector<double>& saved) {
    Clear(wxS("有声音がありません。"));
    reference_ = saved;
    interval_ = result.at("frame_seconds").get<double>();
    hz_ = result.at("f0").get<std::vector<double>>();
    auto read = [](const Json& part, bool accent) {
        return Segment{part.at("text").get<std::string>(), part.at("begin_frame").get<size_t>(),
                       part.at("end_frame").get<size_t>(), accent};
    };
    for (const auto& phone : result.at("phones")) phones_.push_back(read(phone, false));
    for (const auto& phrase : result.at("phrases")) {
        int index = 0;
        for (const auto& mora : phrase.at("moras"))
            moras_.push_back(read(mora, ++index == phrase.at("nucleus").get<int>()));
    }
}

double Graph::X(double frame) const {
    return FromDIP(57) + frame * (GetClientSize().x - FromDIP(74)) / hz_.size();
}

size_t Graph::FrameAt(int x) const {
    return std::min(hz_.size() - 1, static_cast<size_t>((x - X(0)) / (X(1) - X(0))));
}

const Graph::Segment* Graph::Hit(int x) const {
    if (hz_.empty() || x < X(0) || x >= X(hz_.size())) return nullptr;
    const auto f = FrameAt(x);
    for (const auto& p : phones_) if (f >= p.begin && f < p.end) return &p;
    return nullptr;
}

void Graph::Paint(wxPaintEvent&) {
    wxAutoBufferedPaintDC dc(this);
    const ui::Plot plot;
    const auto& gray = plot.muted;
    const auto& line = plot.grid;
    const auto& text = plot.text;
    const bool system = plot.system;
    plot.Prepare(dc);
    const auto size = GetClientSize();
    if (hz_.empty() || size.x <= FromDIP(90)) {
        dc.DrawLabel(message_, GetClientRect(), wxALIGN_CENTER);
        return;
    }
    std::unique_ptr<wxGraphicsContext> g(wxGraphicsContext::Create(dc));
    if (!g) return;
    const double left = X(0), right = X(hz_.size());
    const double row = FromDIP(24), bottom = size.y - 3 * row - FromDIP(ui::tight);
    const double top = FromDIP(ui::inset), plotEnd = bottom - FromDIP(ui::gap);
    auto fill = [&](wxColour colour, double x, double y, double w, double h) {
        g->SetPen(*wxTRANSPARENT_PEN);
        g->SetBrush(wxBrush(colour));
        g->DrawRectangle(x, y, w, h);
    };
    auto rule = [&](wxColour colour, double x, double y, double endX, double endY) {
        g->SetPen(wxPen(colour));
        g->StrokeLine(x, y, endX, endY);
    };
    auto label = [&](const wxString& str, wxColour colour, double x, double y, double space) {
        g->SetFont(GetFont(), system ? text : colour);
        double w, h;
        g->GetTextExtent(str, &w, &h);
        if (w <= space) g->DrawText(str, x - w / 2, y - h / 2);
    };

    double high = 0, low = 1e9;
    for (const auto* series : {&hz_, &reference_}) for (auto value : *series) if (value > 0) {
        low = std::min(low, value);
        high = std::max(high, value);
    }
    if (!high) { low = 0; high = 250; }
    const double margin = std::max(15., (high - low) * .15);
    const double step = std::pow(10., std::floor(std::log10(high - low + 2 * margin)) - 1);
    low = std::max(0., std::floor((low - margin) / step) * step);
    high = std::ceil((high + margin) / step) * step;
    auto y = [&](double value) { return plotEnd - (value - low) / (high - low) * (plotEnd - top); };
    for (const auto& p : phones_) {
        if (!system && (p.text == "sil" || p.text == "pau"))
            fill(wxColour("#F3F6FA"), X(p.begin), top, X(p.end) - X(p.begin), bottom - top + row);
    }
    for (int i = 0; i <= 3; ++i) {
        const double v = low + (high - low) * i / 3.;
        rule(line, left, y(v), right, y(v));
        label(wxString::Format("%.0f", v), gray, left / 2, y(v), left);
    }
    label(wxS("モーラ"), gray, left / 2, bottom + row / 2, left);
    label(wxS("音素"), gray, left / 2, bottom + 1.5 * row, left);
    for (const auto& m : moras_) {
        const double x = X(m.begin), w = X(m.end) - x;
        rule(system ? line : wxColour("#E6ECF3"), x, top, x, bottom);
        if (!system) fill(wxColour(m.accent ? "#FFE8D1" : "#E3EDFC"), x, bottom, std::max(0., w - 1), row);
        if (m.accent) fill(plot.selected, x, bottom, w, FromDIP(2));
        label(wxString::FromUTF8(m.text), m.accent ? plot.selected : text,
              x + w / 2, bottom + row / 2, w - 2);
    }
    for (auto& p : phones_) {
        const double x = X(p.begin), w = X(p.end) - x;
        rule(line, x, bottom + row, x, bottom + 2 * row);
        label(wxString::FromUTF8(p.text), gray, x + w / 2, bottom + row * 1.5, w - 2);
    }
    const double axis = bottom + 2 * row;
    rule(line, left, axis, right, axis);
    const double duration = interval_ * hz_.size();
    const int ticks = std::clamp(int((right - left) / FromDIP(130)), 2, 12);
    for (int i = 0; i <= ticks; ++i) {
        const double t = double(i) / ticks;
        label(Seconds(t * duration), gray, X(t * hz_.size()) - (i == ticks ? FromDIP(11) : 0),
              axis + row / 2, FromDIP(100));
    }
    auto drawCurve = [&](const std::vector<double>& series, const wxPen& pen) {
        auto curve = g->CreatePath();
        const auto count = std::min(series.size(), hz_.size());
        for (size_t i = 0; i < count; ++i) {
            if (series[i] <= 0) continue;
            if (!i || series[i-1] <= 0) curve.MoveToPoint(X(i), y(series[i]));
            curve.AddLineToPoint(X(i + .5), y(series[i]));
            if (i+1 == count || series[i+1] <= 0) curve.AddLineToPoint(X(i+1), y(series[i]));
        }
        g->SetPen(pen);
        g->StrokePath(curve);
    };
    if (!reference_.empty())
        drawCurve(reference_, plot.Curve(this, true));
    drawCurve(hz_, plot.Curve(this));
    if (playTime_ >= 0 && playTime_ < duration) {
        const auto cursor = X(playTime_ / interval_);
        fill(system ? text : wxColour("#079477"), cursor, top, FromDIP(2), axis - top);
    }
    if (Hit(hover_)) {
        rule(text, hover_, top, hover_, axis);
        auto v = hz_[FrameAt(hover_)];
        if (v > 0) {
            const auto r = FromDIP(4);
            g->SetBrush(wxBrush(plot.current));
            g->SetPen(wxPen(plot.background, FromDIP(2)));
            g->DrawEllipse(hover_ - r, y(v) - r, 2 * r, 2 * r);
        }
    }
}
