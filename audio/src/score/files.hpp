// Included inside namespace score. A .score is the portable program, without Rack wiring.
inline Document readScoreFile(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);
    if (!file) throw std::runtime_error("Cannot open the score file.");
    std::string text(maxProgramBytes + 4, '\0');
    file.read(text.data(), text.size());
    if (file.bad()) throw std::runtime_error("Cannot read the score file.");
    text.resize(file.gcount());
    if (text.compare(0, 3, "\xef\xbb\xbf") == 0) text.erase(0, 3);
    if (text.size() > maxProgramBytes) throw std::runtime_error("Maximum score size is 32 KB.");
    auto valid = json_stringn(text.data(), text.size());
    if (!valid || text.find('\0') != std::string::npos) {
        json_decref(valid);
        throw std::runtime_error("Expected UTF-8 score text.");
    }
    json_decref(valid);
    Document blank;
    blank.graph.nodes.fill(Node{});
    return Reader(blank).read(std::move(text));
}
inline void writeScoreFile(const std::filesystem::path& path, const Document& doc) {
    const std::string text = doc.textCode.empty() ? doc.print() : doc.textCode;
    Reader(doc).read(text);
    auto tmp = path;
    tmp += ".tmp-" + std::to_string(rack::random::u64());
    if (std::filesystem::exists(tmp)) throw std::runtime_error("Temporary file already exists.");
    try {
        std::ofstream out(tmp, std::ios::binary);
        if (!out) throw std::runtime_error("Cannot create the score file.");
        out.write(text.data(), text.size());
        out.close();
        if (!out) throw std::runtime_error("Cannot finish writing the score file.");
#ifdef _WIN32
        if (!MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
            throw std::runtime_error("Cannot replace the score file. Check permissions and open files.");
#else
        std::filesystem::rename(tmp, path);
#endif
    } catch (...) {
        std::error_code ignored;
        std::filesystem::remove(tmp, ignored);
        throw;
    }
}
inline void scoreFileDialog(int64_t id, bool save) {
    auto host = sc::findModule<Score>(id);
    if (!host) return;
    if (host->pending) {
        osdialog_message(OSDIALOG_WARNING, OSDIALOG_OK, "Apply or revert the code draft first.");
        return;
    }
    try {
        auto* filters = osdialog_filters_parse("Score:score");
        std::unique_ptr<char, decltype(&std::free)> name(
            osdialog_file(save ? OSDIALOG_SAVE : OSDIALOG_OPEN, nullptr,
                          save ? "Untitled.score" : nullptr, filters), std::free);
        osdialog_filters_free(filters);
        if (!name) return;
        auto path = std::filesystem::u8path(name.get());
        host = sc::findModule<Score>(id);
        if (!host || host->pending) return;
        if (save) {
            if (rack::string::lowercase(path.extension().u8string()) != ".score") {
                path += ".score";
                if (std::filesystem::exists(path) && !osdialog_message(OSDIALOG_WARNING, OSDIALOG_YES_NO,
                    "The file with the .score extension already exists. Replace it?")) return;
            }
            writeScoreFile(path, host->edit);
        } else {
            Edit next = host->edit;
            static_cast<Document&>(next) = readScoreFile(path);
            change(id, next);
        }
    } catch (const std::exception& e) {
        osdialog_message(OSDIALOG_ERROR, OSDIALOG_OK, e.what());
    }
}
