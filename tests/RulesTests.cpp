#include "Rules.h"
#include <stdexcept>
#include <iostream>
#include <limits>

void Expect(bool ok, const char* reason) {
    if (!ok) throw std::runtime_error(reason);
}

int main() {
    try {
        Document doc;
        Validate(Defaults());
        const auto base = Sections()[0].fields[0];
        Expect(base.Default() == 200, "Wrong defaults");
        auto small = Json::parse(R"({"pitch":{"baseHz":220},"duration":{"phoneMs":{"k":80}}})");
        doc.Load(Json::parse(R"({"version":1,"pitch":{"baseHz":230}})"));
        Expect(doc.Current().at("formatVersion") == 1 && !doc.Current().contains("version"), "legacy version");
        doc.Expand();
        Expect(doc.Current().contains("duration") && base.Read(doc.Current()) == 230, "expand");
        doc.Load(small);
        small = doc.Current();
        doc.Change(base, 222, true);
        doc.Change(base, 238, true);
        doc.FinishEdit();
        doc.Undo();
        Expect(doc.Current() == small && !doc.Dirty(), "Coalesce drag");
        doc.Redo();
        doc.MarkSaved();
        doc.Change(PhoneFields("N").at(1), -1.2, false);
        Expect(doc.Dirty() && doc.Current()["microprosody"]["localSt"]["N"] == -1.2, "Local override");
        doc.Undo();
        Expect(!doc.Dirty() && doc.Current().size() == 4 && base.Read(doc.Current()) == 238, "Undo to saved");
        doc.ResetAll();
        Expect(doc.Current() == Defaults() && !doc.CanRedo(), "Reset");
        doc.Undo();
        Expect(!doc.Dirty(), "Undo reset");
        auto saved = doc.Saved();
        doc.Restore(Json::parse(R"({"version":1,"pitch":{"baseHz":226}})"));
        Expect(doc.Dirty() && doc.Saved() == saved && base.Read(doc.Current()) == 226 &&
               doc.Current().at("formatVersion") == 1, "restore must not replace saved state");
        doc.Undo();
        Expect(doc.Current() == saved && !doc.Dirty(), "undo restore");
        doc.Redo();
        Expect(doc.Dirty() && base.Read(doc.Current()) == 226, "redo restore");
        doc.Undo();
        bool invalid = false;
        try { doc.Restore(Json::parse(R"({"pitch":{"baseHz":-1}})")); }
        catch (const std::invalid_argument&) { invalid = true; }
        Expect(invalid && !doc.Dirty() && doc.CanRedo(), "bad backup changed document history");
        for (const auto* text : {"null", "[]", R"({"type":"hts"})", R"({"version":2})", R"({"formatVersion":2})", R"({"version":1,"formatVersion":2})",
             R"({"duration":{"phoneMs":{"K":80}}})", R"({"pitch":{"baseHz":"200"}})",
             R"({"pitch":{"lowSt":-25}})", R"({"duration":{"compensation":1.2}})",
             R"({"microprosody":{"onsetSt":{"i":0}}})", R"({"pitch":{"baseHz":false}})"}) {
            bool rejected = false;
            try { doc.Load(Json::parse(text)); }
            catch (const std::invalid_argument&) { rejected = true; }
            Expect(rejected && base.Read(doc.Current()) == 238, "Invalid file must not replace document");
        }
        doc.Load(Json::object());
        size_t count = 0;
        auto verify = [&](const Field& f) {
            Expect(f.Read(doc.Current()) == f.Default(), "Partial file");
            doc.Change(f, f.min, false);
            doc.Change(f, f.max, false);
            Validate(doc.Current());
            Expect(f.Read(Json::parse(doc.Current().dump())) == f.max, "Round trip");
            ++count;
        };
        for (const auto& section : Sections()) for (const auto& f : section.fields) verify(f);
        for (const auto& name : Phones()) for (const auto& f : PhoneFields(name)) verify(f);
        Expect(count == 106 && Phones().size() == 44, "Missing fields");
        std::cout << "All " << count << " rule parameters passed.\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
