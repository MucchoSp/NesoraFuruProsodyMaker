#pragma once
#include <nlohmann/json.hpp>
#include <filesystem>
#include <string>
#include <vector>

using Json = nlohmann::ordered_json;
namespace fs = std::filesystem;

struct Field {
    // JSON pointer, e.g. /duration/phoneMs/k
    std::string key, label, unit;
    double min, max, step;
    std::string help;
    double sliderMin, sliderMax;
    double Default() const;
    double Read(const Json& settings) const;
    void Check(double value) const;
};

struct Section {
    std::string title;
    std::vector<Field> fields;
};

const Json& Defaults();
const std::vector<Section>& Sections();
const std::vector<std::string>& Phones();
std::vector<Field> PhoneFields(const std::string& phone);
void Validate(const Json& settings);
std::string ReadFile(const fs::path& path);
Json ReadRules(const fs::path& path);

class Document {
    Json current_ = Defaults(), saved_ = current_;
    std::vector<Json> past_, future_;
    std::string editing_;
    void Push(Json next, const std::string& mergeKey);
public:
    const Json& Current() const { return current_; }
    const Json& Saved() const { return saved_; }
    bool Dirty() const { return current_ != saved_; }
    bool CanUndo() const { return !past_.empty(); }
    bool CanRedo() const { return !future_.empty(); }
    void FinishEdit() { editing_.clear(); }
    void Load(Json settings);
    void Restore(Json settings);
    void MarkSaved();
    void Change(const Field& field, double value, bool merge);
    void ResetAll();
    void Expand();
    void Undo();
    void Redo();
};
