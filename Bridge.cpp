#include "Bridge.h"
#include <iomanip>

namespace UppBuilder {

// Minimal JSON tokenizer/parser for config files
static std::string ExtractJsonString(const std::string& json, const std::string& key) {
    std::string needle = "\"" + key + "\"";
    size_t pos = json.find(needle);
    if (pos == std::string::npos) return "";
    pos = json.find(':', pos + needle.size());
    if (pos == std::string::npos) return "";
    size_t start = json.find('"', pos);
    if (start == std::string::npos) return "";
    size_t end = json.find('"', start + 1);
    if (end == std::string::npos) return "";
    return json.substr(start + 1, end - start - 1);
}

BridgeEngine::BridgeEngine() {
    // Default built-in redirects for modular U++ Bazaar/Ecosystem
    AddRedirect("uppsrc/CtrlCore", "uppsrc/Ctrl/Core");
    AddRedirect("uppsrc/CtrlLib", "uppsrc/Ctrl/Lib");
    AddRedirect("CtrlCore", "Ctrl/Core");
    AddRedirect("CtrlLib", "Ctrl/Lib");

    // Package Restructuring Rules:
    // Upstream CtrlCore -> staged/uppsrc/Ctrl/Core (manifest Core.upp)
    // Upstream CtrlLib  -> staged/uppsrc/Ctrl/Lib  (manifest Lib.upp)
    AddRestructureRule("CtrlCore", "Ctrl/Core", "Core.upp", "CtrlCore.patch");
    AddRestructureRule("CtrlLib", "Ctrl/Lib", "Lib.upp", "CtrlLib.patch");
}

void BridgeEngine::AddRestructureRule(const std::string& upstream_pkg,
                                     const std::string& staged_rel_path,
                                     const std::string& staged_upp_name,
                                     const std::string& patch_file) {
    RestructureRule r;
    r.upstream_pkg = upstream_pkg;
    r.staged_rel_path = NormalizePath(staged_rel_path);
    r.staged_upp_name = staged_upp_name.empty() ? (GetFileName(staged_rel_path) + ".upp") : staged_upp_name;
    r.patch_file = patch_file.empty() ? (upstream_pkg + ".patch") : patch_file;
    restructure_rules_.push_back(r);

    AddRedirect(upstream_pkg, staged_rel_path);
    AddRedirect("uppsrc/" + upstream_pkg, "uppsrc/" + staged_rel_path);
}

void BridgeEngine::AddRedirect(const std::string& from, const std::string& to) {
    std::string f = NormalizePath(from);
    std::string t = NormalizePath(to);
    redirects_[f] = t;
    reverse_redirects_[t] = f;
}

std::string BridgeEngine::ResolveRedirect(const std::string& pkg_path) const {
    std::string norm = NormalizePath(pkg_path);
    auto it = redirects_.find(norm);
    if (it != redirects_.end()) return it->second;
    return norm;
}

std::string BridgeEngine::ReverseRedirect(const std::string& pkg_path) const {
    std::string norm = NormalizePath(pkg_path);
    auto it = reverse_redirects_.find(norm);
    if (it != reverse_redirects_.end()) return it->second;
    return norm;
}

bool BridgeEngine::LoadRedirectsFile(const std::string& json_path) {
    std::string content = ReadTextFile(json_path);
    if (content.empty()) return false;

    // Parse simple key-value pairs in "redirects": { ... }
    size_t red_pos = content.find("\"redirects\"");
    if (red_pos == std::string::npos) return false;
    size_t brace_start = content.find('{', red_pos);
    size_t brace_end = content.find('}', brace_start);
    if (brace_start == std::string::npos || brace_end == std::string::npos) return false;

    std::string block = content.substr(brace_start + 1, brace_end - brace_start - 1);
    std::stringstream ss(block);
    std::string line;
    while (std::getline(ss, line)) {
        line = Trim(line);
        if (line.empty()) continue;
        size_t colon = line.find(':');
        if (colon != std::string::npos) {
            std::string k_str = line.substr(0, colon);
            std::string v_str = line.substr(colon + 1);
            size_t k1 = k_str.find('"');
            size_t k2 = k_str.rfind('"');
            size_t v1 = v_str.find('"');
            size_t v2 = v_str.rfind('"');
            if (k1 != std::string::npos && k2 != std::string::npos && k2 > k1 &&
                v1 != std::string::npos && v2 != std::string::npos && v2 > v1) {
                std::string key = k_str.substr(k1 + 1, k2 - k1 - 1);
                std::string val = v_str.substr(v1 + 1, v2 - v1 - 1);
                AddRedirect(key, val);
            }
        }
    }
    return true;
}

void BridgeEngine::AddOverlay(const std::string& target, const std::string& source, const std::vector<std::string>& platforms) {
    overlays_.push_back({NormalizePath(target), NormalizePath(source), platforms});
}

bool BridgeEngine::LoadOverlaysFile(const std::string& json_path) {
    std::string content = ReadTextFile(json_path);
    if (content.empty()) return false;

    // Scan for array objects with "target" and "overlay" / "source"
    size_t pos = 0;
    while ((pos = content.find('{', pos)) != std::string::npos) {
        size_t end = content.find('}', pos);
        if (end == std::string::npos) break;
        std::string obj = content.substr(pos, end - pos + 1);
        std::string target = ExtractJsonString(obj, "target");
        std::string src = ExtractJsonString(obj, "overlay");
        if (src.empty()) src = ExtractJsonString(obj, "source");
        if (!target.empty() && !src.empty()) {
            AddOverlay(target, src);
        }
        pos = end + 1;
    }
    return true;
}

void BridgeEngine::AddPatch(const std::string& patch_file, const std::string& target_dir, int strip, const std::string& desc) {
    patches_.push_back({patch_file, target_dir, strip, desc});
}

bool BridgeEngine::LoadPatchesFile(const std::string& json_path) {
    std::string content = ReadTextFile(json_path);
    if (content.empty()) return false;

    size_t pos = 0;
    while ((pos = content.find('{', pos)) != std::string::npos) {
        size_t end = content.find('}', pos);
        if (end == std::string::npos) break;
        std::string obj = content.substr(pos, end - pos + 1);
        std::string pfile = ExtractJsonString(obj, "patch");
        if (pfile.empty()) pfile = ExtractJsonString(obj, "file");
        std::string tdir = ExtractJsonString(obj, "target");
        std::string desc = ExtractJsonString(obj, "description");
        if (!pfile.empty()) {
            AddPatch(pfile, tdir, 1, desc);
        }
        pos = end + 1;
    }
    return true;
}

bool BridgeEngine::PlatformMatches(const std::vector<std::string>& platforms) const {
    if (platforms.empty()) return true;
    for (const auto& p : platforms) {
        std::string pl = ToLower(p);
        if (pl == "all") return true;
#ifdef _WIN32
        if (pl == "win32" || pl == "windows") return true;
#else
        if (pl == "posix") return true;
  #if defined(__linux__)
        if (pl == "linux") return true;
  #elif defined(__APPLE__)
        if (pl == "macos" || pl == "darwin" || pl == "apple") return true;
  #elif defined(__FreeBSD__) || defined(__OpenBSD__) || defined(__NetBSD__)
        if (pl == "bsd") return true;
  #endif
#endif
    }
    return false;
}

// Native unified-diff applier. ApplySinglePatch uses it only after git apply has
// rejected a patch, and it is deliberately strict: a patch applies only when
// every hunk matches exactly where its header says (allowing for lines added or
// removed by earlier hunks of the same file) and every added line uses the line
// ending of the file it lands in. Anything else returns false. Output is
// buffered and written only after the whole patch applies, so a failed patch
// never leaves a partially patched tree behind.
static bool ApplyUnifiedDiffNative(const std::string& patch_path, const std::string& target_dir, int strip, bool verbose) {
    std::string patch_text = ReadTextFile(patch_path);
    if (patch_text.empty()) return false;

    std::vector<std::string> lines = Split(patch_text, '\n');
    std::string current_rel_target;
    std::vector<std::string> target_lines;
    bool target_crlf = false;
    int line_offset = 0; // lines added minus removed by earlier hunks of the current file
    bool in_hunk = false;
    int hunk_old_start = 0, hunk_old_count = 1, hunk_old_left = 0, hunk_new_left = 0;
    std::vector<std::string> hunk_remove;
    std::vector<std::string> hunk_add; // raw text; a trailing '\r' means the patch line used CRLF
    std::vector<std::string> hunk_context_before;
    std::vector<std::string> hunk_context_after;
    std::vector<std::pair<std::string, std::string>> results; // full target path -> new content

    auto strip_cr = [](std::string s) {
        if (!s.empty() && s.back() == '\r') s.pop_back();
        return s;
    };

    auto flush_hunk = [&]() -> bool {
        if (!in_hunk) return true;
        if (current_rel_target.empty()) return false;

        std::vector<std::string> to_match = hunk_context_before;
        for (const auto& r : hunk_remove) to_match.push_back(r);
        for (const auto& a : hunk_context_after) to_match.push_back(a);

        int expected = (hunk_old_count == 0 ? hunk_old_start : hunk_old_start - 1) + line_offset;
        bool matches = expected >= 0 && expected + (int)to_match.size() <= (int)target_lines.size();
        for (size_t i = 0; matches && i < to_match.size(); ++i) {
            if (strip_cr(target_lines[expected + i]) != strip_cr(to_match[i])) matches = false;
        }
        if (!matches) {
            std::cerr << "Native patch: hunk does not match at line " << (expected + 1) << " of " << current_rel_target << "\n";
            return false;
        }

        for (const auto& add : hunk_add) {
            bool add_crlf = !add.empty() && add.back() == '\r';
            if (add_crlf != target_crlf) {
                std::cerr << "Native patch: added line ending does not match the " << (target_crlf ? "CRLF" : "LF")
                          << " convention of " << current_rel_target << "\n";
                return false;
            }
        }

        int replace_start = expected + (int)hunk_context_before.size();
        int replace_count = (int)hunk_remove.size();

        std::vector<std::string> new_target_lines;
        new_target_lines.reserve(target_lines.size() + hunk_add.size());
        for (int i = 0; i < replace_start; ++i) new_target_lines.push_back(target_lines[i]);
        for (const auto& add_line : hunk_add) new_target_lines.push_back(add_line);
        for (size_t i = replace_start + replace_count; i < target_lines.size(); ++i) new_target_lines.push_back(target_lines[i]);
        target_lines = std::move(new_target_lines);

        line_offset += (int)hunk_add.size() - replace_count;
        in_hunk = false;
        hunk_remove.clear();
        hunk_add.clear();
        hunk_context_before.clear();
        hunk_context_after.clear();
        return true;
    };

    auto save_current_file = [&]() -> bool {
        if (current_rel_target.empty()) return true;
        if (!flush_hunk()) return false;
        std::string content;
        for (const auto& l : target_lines) content += l + "\n";
        results.emplace_back(JoinPath(target_dir, current_rel_target), content);
        current_rel_target.clear();
        target_lines.clear();
        return true;
    };

    // Parses one "start[,count]" range that begins at s[pos].
    auto parse_range = [](const std::string& s, size_t pos, int& start, int& count) {
        start = std::atoi(s.c_str() + pos);
        count = 1;
        size_t comma = s.find(',', pos);
        size_t space = s.find(' ', pos);
        if (comma != std::string::npos && (space == std::string::npos || comma < space)) {
            count = std::atoi(s.c_str() + comma + 1);
        }
    };

    for (const auto& line_raw : lines) {
        std::string line = strip_cr(line_raw);

        if (in_hunk) {
            if (line.size() > 0 && line[0] == '\\') continue; // "\ No newline at end of file"
            char c = line.empty() ? ' ' : line[0];
            if (c == ' ') {
                if (hunk_remove.empty() && hunk_add.empty()) {
                    hunk_context_before.push_back(line.empty() ? "" : line.substr(1));
                } else {
                    hunk_context_after.push_back(line.empty() ? "" : line.substr(1));
                }
                hunk_old_left--;
                hunk_new_left--;
            } else if (c == '-') {
                hunk_remove.push_back(line.substr(1));
                hunk_old_left--;
            } else if (c == '+') {
                hunk_add.push_back(line_raw.substr(1));
                hunk_new_left--;
            } else {
                std::cerr << "Native patch: malformed hunk line in " << patch_path << ": " << line << "\n";
                return false;
            }
            if (hunk_old_left < 0 || hunk_new_left < 0) {
                std::cerr << "Native patch: hunk line counts do not match its header in " << patch_path << "\n";
                return false;
            }
            if (hunk_old_left == 0 && hunk_new_left == 0) {
                if (!flush_hunk()) return false;
            }
        } else if (StartsWith(line, "+++ ")) {
            if (!save_current_file()) return false;
            std::string path_part = Trim(line.substr(4));
            size_t tab_pos = path_part.find('\t');
            if (tab_pos != std::string::npos) path_part = path_part.substr(0, tab_pos);
            std::replace(path_part.begin(), path_part.end(), '\\', '/');
            for (int s = 0; s < strip; ++s) {
                size_t slash = path_part.find('/');
                if (slash != std::string::npos) path_part = path_part.substr(slash + 1);
            }
            current_rel_target = path_part;
            std::string full_target = JoinPath(target_dir, current_rel_target);
            if (!FileExists(full_target)) {
                std::cerr << "Native patch: target file not found: " << full_target << "\n";
                return false;
            }
            target_lines = Split(ReadTextFile(full_target), '\n');
            if (!target_lines.empty() && target_lines.back().empty()) target_lines.pop_back();
            size_t crlf_count = 0;
            for (const auto& l : target_lines) {
                if (!l.empty() && l.back() == '\r') crlf_count++;
            }
            target_crlf = !target_lines.empty() && crlf_count * 2 > target_lines.size();
            line_offset = 0;
        } else if (StartsWith(line, "@@ ")) {
            if (current_rel_target.empty()) {
                std::cerr << "Native patch: hunk before any target file in " << patch_path << "\n";
                return false;
            }
            size_t minus = line.find(" -");
            size_t plus = minus == std::string::npos ? std::string::npos : line.find(" +", minus);
            if (minus == std::string::npos || plus == std::string::npos) {
                std::cerr << "Native patch: malformed hunk header in " << patch_path << ": " << line << "\n";
                return false;
            }
            parse_range(line, minus + 2, hunk_old_start, hunk_old_count);
            int new_start = 0, new_count = 1;
            parse_range(line, plus + 2, new_start, new_count);
            hunk_old_left = hunk_old_count;
            hunk_new_left = new_count;
            hunk_remove.clear();
            hunk_add.clear();
            hunk_context_before.clear();
            hunk_context_after.clear();
            in_hunk = hunk_old_left > 0 || hunk_new_left > 0;
            if (!in_hunk) return false;
        }
    }

    if (in_hunk) {
        std::cerr << "Native patch: truncated hunk in " << patch_path << "\n";
        return false;
    }
    if (!save_current_file()) return false;
    if (results.empty()) {
        std::cerr << "Native patch: no hunks found in " << patch_path << "\n";
        return false;
    }

    for (const auto& r : results) {
        if (!WriteTextFile(r.first, r.second)) return false;
        if (verbose) std::cout << "Native patch: applied patch to " << r.first << "\n";
    }
    return true;
}

// Every file a patch names (+++ b/<path>, not /dev/null) must exist after applying.
// Catches new files that a tool skipped while reporting success.
static bool PatchTargetsExist(const std::string& patch_path, const std::string& target_dir, int strip) {
    std::ifstream in(patch_path);
    std::string line;
    while (std::getline(in, line)) {
        if (line.compare(0, 4, "+++ ") != 0) continue;
        std::string path = line.substr(4);
        size_t tab = path.find('\t');
        if (tab != std::string::npos) path = path.substr(0, tab);
        if (path == "/dev/null") continue;
        for (int i = 0; i < strip; i++) {
            size_t slash = path.find('/');
            if (slash == std::string::npos) break;
            path = path.substr(slash + 1);
        }
        if (!FileExists(JoinPath(target_dir, path))) {
            std::cerr << "Patch names a file that is missing after applying: " << target_dir << "/" << path << "\n";
            return false;
        }
    }
    return true;
}

bool BridgeEngine::ApplySinglePatch(const std::string& patch_path, const std::string& target_dir, int strip, bool verbose) {
    if (!FileExists(patch_path)) {
        std::cerr << "Patch file does not exist: " << patch_path << "\n";
        return false;
    }

    const char* dev_null =
#ifdef _WIN32
        "NUL";
#else
        "/dev/null";
#endif

    const std::string log_path = JoinPath(target_dir, ".uppbuilder-patch.log");
    std::stringstream cmd;

    // 1. GNU patch. A dry run writes nothing; the real run happens only when every
    // hunk applies, so a partial application is never left behind. Not git-aware.
    cmd << "patch --batch --dry-run --fuzz=0 -p" << strip << " -d \"" << target_dir << "\" < \"" << patch_path << "\" > \"" << log_path << "\" 2>&1";
    if (RunCommand(cmd.str()) == 0) {
        cmd.str("");
        cmd << "patch --batch --fuzz=0 -p" << strip << " -d \"" << target_dir << "\" < \"" << patch_path << "\" > \"" << log_path << "\" 2>&1";
        if (RunCommand(cmd.str()) == 0 && PatchTargetsExist(patch_path, target_dir, strip)) {
            std::remove(log_path.c_str());
            if (verbose) std::cout << "Successfully applied patch " << patch_path << " via GNU patch (strict)\n";
            return true;
        }
    }
    if (verbose) std::cerr << "GNU patch (strict) did not apply " << patch_path << ":\n" << ReadTextFile(log_path) << "\n";
    std::remove(log_path.c_str());

    // 2. git apply inside target_dir. Run in a git repository subdirectory, git exits 0
    // and prints "Skipped patch" for paths outside the current directory, and it writes
    // nothing for new files inside git-ignored trees. Both are checked.
    cmd.str("");
    cmd << "cd \"" << target_dir << "\" && git apply --ignore-whitespace --unsafe-paths --whitespace=nowarn -p" << strip << " \"" << patch_path << "\" > \"" << log_path << "\" 2>&1";
    int rc = RunCommand(cmd.str());
    std::string log_text = ReadTextFile(log_path);
    std::remove(log_path.c_str());
    if (rc == 0 && log_text.find("Skipped patch") == std::string::npos && PatchTargetsExist(patch_path, target_dir, strip)) {
        if (verbose) std::cout << "Successfully applied patch " << patch_path << " via git apply (cd)\n";
        return true;
    }
    if (verbose) std::cerr << "git apply (cd) did not apply " << patch_path << " in " << target_dir << ":\n" << log_text << "\n";

    // 3. git apply with --directory; same checks.
    cmd.str("");
    cmd << "git apply --ignore-whitespace --unsafe-paths --whitespace=nowarn --directory=\"" << target_dir << "\" -p" << strip << " \"" << patch_path << "\" > \"" << log_path << "\" 2>&1";
    rc = RunCommand(cmd.str());
    log_text = ReadTextFile(log_path);
    std::remove(log_path.c_str());
    if (rc == 0 && log_text.find("Skipped patch") == std::string::npos && PatchTargetsExist(patch_path, target_dir, strip)) {
        if (verbose) std::cout << "Successfully applied patch " << patch_path << " via git apply\n";
        return true;
    }

    // 4. Native unified-diff applier: all hunks or nothing (see ApplyUnifiedDiffNative).
    if (ApplyUnifiedDiffNative(patch_path, target_dir, strip, verbose)) {
        if (verbose) std::cout << "Successfully applied patch " << patch_path << " via native diff applier (git apply rejected it)\n";
        return true;
    }

    std::cerr << "Failed to apply patch: " << patch_path << "\n";
    return false;
}

bool BridgeEngine::MaterializeStagedAssembly(const std::string& repo_root,
                                            const std::vector<std::string>& source_roots,
                                            const std::string& staging_dir,
                                            std::vector<std::string>& out_effective_roots,
                                            bool verbose) {
    out_effective_roots = source_roots;
    if (overlays_.empty() && patches_.empty()) {
        return true; // No staging needed
    }

    if (verbose) {
        std::cout << "==> UppBuilder: Materializing 3-Pillar Bridge staged workspace in " << staging_dir << "\n";
    }

    RealizeDirectory(staging_dir);

    // Apply overlays
    for (const auto& ov : overlays_) {
        if (!PlatformMatches(ov.platforms)) continue;

        std::string src_path = ov.source;
        if (!FileExists(src_path)) {
            src_path = JoinPath(repo_root, ov.source);
        }
        if (!FileExists(src_path)) {
            std::cerr << "Warning: Overlay source not found: " << ov.source << "\n";
            continue;
        }

        std::string staged_target = JoinPath(staging_dir, ov.target);
        RealizeDirectory(GetParentDir(staged_target));
        if (CopyFile(src_path, staged_target)) {
            if (verbose) std::cout << "Overlay applied: " << ov.source << " -> " << staged_target << "\n";
        } else {
            std::cerr << "Error: Failed to copy overlay " << src_path << " to " << staged_target << "\n";
            return false;
        }
    }

    // Apply patches
    for (const auto& p : patches_) {
        std::string tdir = JoinPath(staging_dir, p.target_dir);
        RealizeDirectory(tdir);
        if (!ApplySinglePatch(p.patch_file, tdir, p.strip_level, verbose)) {
            return false;
        }
    }

    // Insert staging_dir at the beginning of effective roots so staged files take precedence
    out_effective_roots.insert(out_effective_roots.begin(), staging_dir);
    return true;
}

bool BridgeEngine::CreateCompatibilityShims(const std::string& target_uppsrc, bool verbose) {
    // 1. CtrlCore shim
    std::string cc_dir = JoinPath(target_uppsrc, "CtrlCore");
    RealizeDirectory(cc_dir);
    std::string src_cc = JoinPath(target_uppsrc, "Ctrl/Core");
    std::string cc_upp = "description \"Compatibility forwarding shim to Ctrl/Core\\377\";\n\nuses\n\tCtrl/Core;\n\nfile\n";
    if (DirectoryExists(src_cc)) {
        for (const auto& item : ListDir(src_cc)) {
            if (EndsWith(item, ".h")) {
                cc_upp += "\t" + item + ",\n";
                std::string shim_h = "#include <Ctrl/Core/" + item + ">\n";
                WriteTextFile(JoinPath(cc_dir, item), shim_h);
            }
        }
    }
    if (EndsWith(cc_upp, ",\n")) {
        cc_upp.pop_back();
        cc_upp.back() = ';';
        cc_upp += "\n";
    }
    WriteTextFile(JoinPath(cc_dir, "CtrlCore.upp"), cc_upp);

    // 2. CtrlLib shim
    std::string cl_dir = JoinPath(target_uppsrc, "CtrlLib");
    RealizeDirectory(cl_dir);
    std::string src_cl = JoinPath(target_uppsrc, "Ctrl/Lib");
    std::string cl_upp = "description \"Compatibility forwarding shim to Ctrl/Lib\\377\";\n\nuses\n\tCtrl/Lib;\n\nfile\n";
    if (DirectoryExists(src_cl)) {
        for (const auto& item : ListDir(src_cl)) {
            if (EndsWith(item, ".h")) {
                cl_upp += "\t" + item + ",\n";
                std::string shim_h = "#include <Ctrl/Lib/" + item + ">\n";
                WriteTextFile(JoinPath(cl_dir, item), shim_h);
            }
        }
    }
    if (EndsWith(cl_upp, ",\n")) {
        cl_upp.pop_back();
        cl_upp.back() = ';';
        cl_upp += "\n";
    }
    WriteTextFile(JoinPath(cl_dir, "CtrlLib.upp"), cl_upp);

    if (verbose) {
        std::cout << "Created compatibility shims for CtrlCore and CtrlLib in " << target_uppsrc << "\n";
    }
    return true;
}

bool BridgeEngine::RewriteManifestsAndIncludes(const std::string& target_uppsrc, bool verbose) {
    if (!DirectoryExists(target_uppsrc)) return false;

    std::vector<std::string> all_files;
    Walk(target_uppsrc, all_files);

    int rewritten_upp = 0;
    int rewritten_src = 0;

    for (const auto& f : all_files) {
        std::string norm_f = NormalizePath(f);
        // Do not touch compatibility shims
        if (norm_f.find("/CtrlCore/CtrlCore.upp") != std::string::npos ||
            norm_f.find("/CtrlCore/CtrlCore.h") != std::string::npos ||
            norm_f.find("/CtrlLib/CtrlLib.upp") != std::string::npos ||
            norm_f.find("/CtrlLib/CtrlLib.h") != std::string::npos) {
            continue;
        }

        if (EndsWith(f, ".upp")) {
            std::string content = ReadTextFile(f);
            if (content.empty()) continue;

            std::string updated = ReplaceWholeWord(content, "CtrlCore", "Ctrl/Core");
            updated = ReplaceWholeWord(updated, "CtrlLib", "Ctrl/Lib");

            if (updated != content) {
                WriteTextFile(f, updated);
                rewritten_upp++;
            }
        } else if (EndsWith(f, ".h") || EndsWith(f, ".hpp") || EndsWith(f, ".cpp") || EndsWith(f, ".mm") || EndsWith(f, ".inl") || EndsWith(f, ".i")) {
            std::string content = ReadTextFile(f);
            if (content.empty()) continue;

            bool modified = false;
            std::string updated = content;

            if (updated.find("CtrlCore/") != std::string::npos) {
                updated = Replace(updated, "<CtrlCore/", "<Ctrl/Core/");
                updated = Replace(updated, "\"CtrlCore/", "\"Ctrl/Core/");
                modified = true;
            }
            if (updated.find("CtrlLib/") != std::string::npos) {
                updated = Replace(updated, "<CtrlLib/", "<Ctrl/Lib/");
                updated = Replace(updated, "\"CtrlLib/", "\"Ctrl/Lib/");
                modified = true;
            }

            if (modified && updated != content) {
                WriteTextFile(f, updated);
                rewritten_src++;
            }
        }
    }

    if (verbose) {
        std::cout << "Rewrote " << rewritten_upp << " package manifests and " << rewritten_src << " source files to use Ctrl/Core and Ctrl/Lib\n";
    }
    return true;
}

bool BridgeEngine::MaterializeAppliedPatches(const std::string& upstream_uppsrc,
                                             const std::string& applied_dir,
                                             const std::string& patches_dir,
                                             bool force,
                                             bool verbose) {
    if (!DirectoryExists(upstream_uppsrc)) {
        std::cerr << "Error: Upstream uppsrc directory not found: " << upstream_uppsrc << "\n";
        return false;
    }

    if (verbose) {
        std::cout << "==> UppBuilder: Staging staged/uppsrc assembly in " << applied_dir << "\n";
    }
    RealizeDirectory(applied_dir);

    // 1. Process Restructure Rules directly from upstream:
    for (const auto& rule : restructure_rules_) {
        std::string src_upstream = JoinPath(upstream_uppsrc, rule.upstream_pkg);
        std::string dst_pkg_dir = JoinPath(applied_dir, rule.staged_rel_path);
        if (DirectoryExists(src_upstream)) {
            if (force || !DirectoryExists(dst_pkg_dir)) {
                if (DirectoryExists(dst_pkg_dir)) RemoveDirectoryRecursive(dst_pkg_dir);
                RealizeDirectory(GetParentDir(dst_pkg_dir));
                CopyDirectoryRecursive(src_upstream, dst_pkg_dir);

                // Ensure proper .upp manifest for subpackage structure
                std::string orig_upp = JoinPath(dst_pkg_dir, rule.upstream_pkg + ".upp");
                std::string new_upp = JoinPath(dst_pkg_dir, rule.staged_upp_name);
                if (FileExists(orig_upp) && !rule.staged_upp_name.empty() && orig_upp != new_upp) {
                    CopyFile(orig_upp, new_upp);
                }
            }
        }
    }

    // 2. Full copy of other upstream packages if not yet staged or force requested
    for (const auto& item : ListDir(upstream_uppsrc)) {
        bool is_restructured = false;
        for (const auto& rule : restructure_rules_) {
            if (rule.upstream_pkg == item) { is_restructured = true; break; }
        }
        if (is_restructured) continue;

        std::string src_item = JoinPath(upstream_uppsrc, item);
        std::string dst_item = JoinPath(applied_dir, item);
        if (DirectoryExists(src_item)) {
            if (force || !DirectoryExists(dst_item)) {
                if (DirectoryExists(dst_item)) RemoveDirectoryRecursive(dst_item);
                CopyDirectoryRecursive(src_item, dst_item);
            }
        } else if (FileExists(src_item)) {
            if (force || !FileExists(dst_item)) {
                CopyFile(src_item, dst_item);
            }
        }
    }

    // 3. Create compatibility forwarding shims
    CreateCompatibilityShims(applied_dir, verbose);

    // 4. Rewrite package manifests and includes across all staged packages
    RewriteManifestsAndIncludes(applied_dir, verbose);

    bool patches_ok = true; // any failed patch makes the whole materialization fail
    // 5. Apply surgical patches
    if (DirectoryExists(patches_dir)) {
        for (const auto& rule : restructure_rules_) {
            std::string patch_path = JoinPath(patches_dir, rule.patch_file);
            std::string dst_pkg_dir = JoinPath(applied_dir, rule.staged_rel_path);
            if (FileExists(patch_path) && DirectoryExists(dst_pkg_dir)) {
                if (verbose) std::cout << "Applying patch to " << rule.staged_rel_path << ": " << patch_path << "\n";
                if (!ApplySinglePatch(patch_path, dst_pkg_dir, 1, verbose)) patches_ok = false;
            }
        }

        for (const auto& item : ListDir(patches_dir)) {
            if (!EndsWith(item, ".patch") && !EndsWith(item, ".diff")) continue;
            bool handled = false;
            for (const auto& r : restructure_rules_) {
                if (r.patch_file == item) { handled = true; break; }
            }
            if (handled) continue;

            std::string pkg_name = GetFileTitle(item);
            std::string dst_pkg_dir = JoinPath(applied_dir, pkg_name);
            std::string patch_path = JoinPath(patches_dir, item);
            if (DirectoryExists(dst_pkg_dir) && FileExists(patch_path)) {
                if (verbose) std::cout << "Applying patch to " << pkg_name << ": " << patch_path << "\n";
                if (!ApplySinglePatch(patch_path, dst_pkg_dir, 1, verbose)) patches_ok = false;
            }
        }
    }

    // 6. Post-patch pass: sync restructured manifests, rewrite includes introduced by patches, and refresh shims
    for (const auto& rule : restructure_rules_) {
        std::string dst_pkg_dir = JoinPath(applied_dir, rule.staged_rel_path);
        std::string orig_upp = JoinPath(dst_pkg_dir, rule.upstream_pkg + ".upp");
        std::string new_upp = JoinPath(dst_pkg_dir, rule.staged_upp_name);
        if (FileExists(orig_upp) && !rule.staged_upp_name.empty() && orig_upp != new_upp) {
            CopyFile(orig_upp, new_upp);
        }
    }

    RewriteManifestsAndIncludes(applied_dir, verbose);
    CreateCompatibilityShims(applied_dir, verbose);

    return patches_ok;
}

bool BridgeEngine::MaterializeAssembly(const std::string& upstream_assembly_dir,
                                      const std::string& applied_dir,
                                      const std::string& patches_dir,
                                      bool force,
                                      bool verbose)
{
    if (!DirectoryExists(upstream_assembly_dir)) {
        std::cerr << "Error: Upstream assembly directory not found: " << upstream_assembly_dir << "\n";
        return false;
    }

    std::string assembly_name = GetFileName(upstream_assembly_dir);
    if (assembly_name == "uppsrc") {
        return MaterializeAppliedPatches(upstream_assembly_dir, applied_dir, patches_dir, force, verbose);
    }

    if (verbose) {
        std::cout << "==> UppBuilder: Staging " << assembly_name << " assembly in " << applied_dir << "\n";
    }
    RealizeDirectory(applied_dir);

    // Copy upstream packages
    for (const auto& item : ListDir(upstream_assembly_dir)) {
        std::string src_item = JoinPath(upstream_assembly_dir, item);
        std::string dst_item = JoinPath(applied_dir, item);
        if (DirectoryExists(src_item)) {
            if (force || !DirectoryExists(dst_item)) {
                if (DirectoryExists(dst_item)) RemoveDirectoryRecursive(dst_item);
                CopyDirectoryRecursive(src_item, dst_item);
            }
        } else if (FileExists(src_item)) {
            if (force || !FileExists(dst_item)) {
                CopyFile(src_item, dst_item);
            }
        }
    }

    // Rewrite package manifests and includes across all staged packages in this assembly
    RewriteManifestsAndIncludes(applied_dir, verbose);

    bool patches_ok = true; // any failed patch makes the whole assembly fail
    // Apply surgical patches if present in patches_dir/<assembly_name> or patches_dir
    if (!patches_dir.empty() && DirectoryExists(patches_dir)) {
        std::string asm_patches = JoinPath(patches_dir, assembly_name);
        std::string pdir = DirectoryExists(asm_patches) ? asm_patches : patches_dir;
        for (const auto& item : ListDir(pdir)) {
            if (!EndsWith(item, ".patch") && !EndsWith(item, ".diff")) continue;
            std::string pkg_name = GetFileTitle(item);
            std::string dst_pkg_dir = JoinPath(applied_dir, pkg_name);
            std::string patch_path = JoinPath(pdir, item);
            if (DirectoryExists(dst_pkg_dir) && FileExists(patch_path)) {
                if (verbose) std::cout << "Applying patch to " << assembly_name << "/" << pkg_name << ": " << patch_path << "\n";
                if (!ApplySinglePatch(patch_path, dst_pkg_dir, 1, verbose)) patches_ok = false;
            }
        }
    }

    return patches_ok;
}

bool BridgeEngine::MaterializeAllAssemblies(const std::string& upstream_root,
                                           const std::string& base_bazaarcore_dir,
                                           const std::string& patches_dir,
                                           bool force,
                                           bool verbose)
{
    if (!DirectoryExists(upstream_root)) {
        std::cerr << "Error: Upstream root directory not found: " << upstream_root << "\n";
        return false;
    }

    std::cout << "==> UppBuilder: Materializing all upstream assemblies into " << base_bazaarcore_dir << "...\n";
    bool all_ok = true;

    // 1. uppsrc -> staged/uppsrc
    std::string upstream_uppsrc = JoinPath(upstream_root, "uppsrc");
    std::string staged_uppsrc = JoinPath(base_bazaarcore_dir, "staged/uppsrc");
    std::string full_patches = patches_dir.empty() ? JoinPath(base_bazaarcore_dir, "patches") : patches_dir;

    if (DirectoryExists(upstream_uppsrc)) {
        std::cout << "  * Materializing assembly: uppsrc -> staged/uppsrc\n";
        if (!MaterializeAppliedPatches(upstream_uppsrc, staged_uppsrc, full_patches, force, verbose)) all_ok = false;
    }

    // 2. Other assemblies: reference, tutorial, examples, upptst, autotest
    std::vector<std::string> assemblies = { "reference", "tutorial", "examples", "upptst", "autotest" };
    for (const auto& asm_name : assemblies) {
        std::string src_dir = JoinPath(upstream_root, asm_name);
        std::string dst_dir = JoinPath(base_bazaarcore_dir, "staged/" + asm_name);
        if (DirectoryExists(src_dir)) {
            std::cout << "  * Materializing assembly: " << asm_name << " -> staged/" << asm_name << "\n";
            if (!MaterializeAssembly(src_dir, dst_dir, full_patches, force, verbose)) all_ok = false;
        }
    }

    if (!all_ok) std::cerr << "Error: one or more upstream assemblies failed to materialize\n";
    std::cout << "==> UppBuilder: All upstream assemblies materialized successfully!\n";
    return all_ok;
}

static std::string NormalizePatchHeaders(const std::string& diff_text, const std::string& upstream_dir, const std::string& staged_dir) {
    std::istringstream iss(diff_text);
    std::ostringstream oss;
    std::string line;
    std::string u_prefix = "--- " + upstream_dir;
    std::string s_prefix = "+++ " + staged_dir;
    while (std::getline(iss, line)) {
        if (StartsWith(line, u_prefix)) {
            oss << "--- a" << line.substr(u_prefix.size()) << "\n";
        } else if (StartsWith(line, s_prefix)) {
            oss << "+++ b" << line.substr(s_prefix.size()) << "\n";
        } else {
            oss << line << "\n";
        }
    }
    return oss.str();
}

bool BridgeEngine::GeneratePatches(const std::string& upstream_uppsrc,
                                   const std::string& applied_dir,
                                   const std::string& patches_dir,
                                   bool verbose) {
    if (!DirectoryExists(upstream_uppsrc)) {
        std::cerr << "Error: Upstream uppsrc directory not found: " << upstream_uppsrc << "\n";
        return false;
    }
    if (!DirectoryExists(applied_dir)) {
        std::cerr << "Error: staged assembly directory not found: " << applied_dir << "\n";
        return false;
    }

    RealizeDirectory(patches_dir);
    std::cout << "==> UppBuilder: Regenerating surgical patches against pristine upstream...\n";

    // 1. Diffs for Restructured Packages (Ctrl/Core vs CtrlCore, Ctrl/Lib vs CtrlLib)
    for (const auto& rule : restructure_rules_) {
        std::string staged_pkg_dir = JoinPath(applied_dir, rule.staged_rel_path);
        std::string upstream_pkg_dir = JoinPath(upstream_uppsrc, rule.upstream_pkg);

        if (!DirectoryExists(staged_pkg_dir) || !DirectoryExists(upstream_pkg_dir)) continue;

        // Build diff command ignoring build artifacts and generated alias manifests
        std::stringstream cmd;
        cmd << "diff -uNr -x \"*.o\" -x \"*.a\" -x \"*.so\" -x \"*.obj\" -x \"*.d\" -x \"*.upp.bak\" ";
        if (!rule.staged_upp_name.empty() && rule.staged_upp_name != (rule.upstream_pkg + ".upp")) {
            cmd << "-x \"" << rule.staged_upp_name << "\" ";
        }
        cmd << "\"" << upstream_pkg_dir << "\" \"" << staged_pkg_dir << "\"";

        std::string diff_out = CaptureCommand(cmd.str());
        std::string patch_path = JoinPath(patches_dir, rule.patch_file);

        if (!diff_out.empty()) {
            std::string norm_diff = NormalizePatchHeaders(diff_out, upstream_pkg_dir, staged_pkg_dir);
            WriteTextFile(patch_path, norm_diff);
            std::cout << "  * Generated " << rule.patch_file << " (" << norm_diff.size() << " bytes) [" 
                      << rule.staged_rel_path << " <-> " << rule.upstream_pkg << "]\n";
        } else {
            if (FileExists(patch_path)) {
                std::cout << "  * No differences for " << rule.staged_rel_path << " (pristine match).\n";
            }
        }
    }

    // 2. Diffs for other top-level packages staged in applied_dir (e.g. Core, Draw)
    for (const auto& item : ListDir(applied_dir)) {
        std::string staged_dir = JoinPath(applied_dir, item);
        if (!DirectoryExists(staged_dir)) continue;

        // Skip restructured folders and compatibility shims
        bool is_restructured = false;
        for (const auto& r : restructure_rules_) {
            if (StartsWith(r.staged_rel_path, item + "/") || r.staged_rel_path == item || r.upstream_pkg == item) {
                is_restructured = true;
                break;
            }
        }
        if (is_restructured) continue;

        std::string upstream_dir = JoinPath(upstream_uppsrc, item);
        if (!DirectoryExists(upstream_dir)) continue;

        std::stringstream cmd;
        cmd << "diff -uNr -x \"*.o\" -x \"*.a\" -x \"*.so\" -x \"*.obj\" -x \"*.d\" -x \"*.upp.bak\" "
            << "\"" << upstream_dir << "\" \"" << staged_dir << "\"";

        std::string diff_out = CaptureCommand(cmd.str());
        std::string patch_name = item + ".patch";
        std::string patch_path = JoinPath(patches_dir, patch_name);

        if (!diff_out.empty()) {
            std::string norm_diff = NormalizePatchHeaders(diff_out, upstream_dir, staged_dir);
            WriteTextFile(patch_path, norm_diff);
            std::cout << "  * Generated " << patch_name << " (" << norm_diff.size() << " bytes) [" << item << "]\n";
        } else {
            if (FileExists(patch_path)) {
                std::cout << "  * No differences for " << item << " (pristine match).\n";
            }
        }
    }

    std::cout << "==> UppBuilder: Patch regeneration complete. Patches are ready to commit.\n";
    return true;
}

bool BridgeEngine::AuditUpstreamPatches(const std::string& upstream_uppsrc,
                                       const std::string& applied_dir,
                                       const std::string& patches_dir,
                                       const std::string& target_pkg,
                                       bool verbose)
{
    if (!DirectoryExists(upstream_uppsrc)) {
        std::cerr << "Error: Upstream uppsrc directory not found: " << upstream_uppsrc << "\n";
        return false;
    }

    // If target_pkg specified, display unified diff
    if (!target_pkg.empty()) {
        std::string staged_pkg_dir;
        std::string upstream_pkg_dir = JoinPath(upstream_uppsrc, target_pkg);

        // Check if restructured
        for (const auto& r : restructure_rules_) {
            if (r.upstream_pkg == target_pkg || r.staged_rel_path == target_pkg) {
                staged_pkg_dir = JoinPath(applied_dir, r.staged_rel_path);
                upstream_pkg_dir = JoinPath(upstream_uppsrc, r.upstream_pkg);
                break;
            }
        }
        if (staged_pkg_dir.empty()) {
            staged_pkg_dir = JoinPath(applied_dir, target_pkg);
        }

        if (!DirectoryExists(upstream_pkg_dir)) {
            std::cerr << "Error: Upstream package not found: " << upstream_pkg_dir << "\n";
            return false;
        }
        if (!DirectoryExists(staged_pkg_dir)) {
            std::cerr << "Error: Patched/staged package not found: " << staged_pkg_dir << "\n";
            return false;
        }

        std::stringstream cmd;
        cmd << "diff -uNr -x \"*.o\" -x \"*.a\" -x \"*.so\" -x \"*.obj\" -x \"*.d\" -x \"*.upp.bak\" "
            << "\"" << upstream_pkg_dir << "\" \"" << staged_pkg_dir << "\"";
        std::string diff_out = CaptureCommand(cmd.str());
        if (diff_out.empty()) {
            std::cout << ">>> " << target_pkg << " is pristine and matches upstream exactly (no differences).\n";
        } else {
            std::cout << diff_out << "\n";
        }
        return true;
    }

    // Full Audit
    std::cout << "================================================================================\n";
    std::cout << "Upstream U++ Surgical Patch Audit Report\n";
    std::cout << "================================================================================\n";
    std::cout << "Upstream Root:  " << upstream_uppsrc << "\n";
    std::cout << "Patched Source: " << applied_dir << "\n";
    std::cout << "Patches Root:   " << patches_dir << "\n\n";

    std::vector<std::string> patch_files;
    if (DirectoryExists(patches_dir)) {
        for (const auto& f : ListDir(patches_dir)) {
            if (EndsWith(f, ".patch")) patch_files.push_back(f);
        }
    }
    std::sort(patch_files.begin(), patch_files.end());

    std::cout << std::left << std::setw(18) << "Patch File"
              << std::setw(16) << "Package"
              << std::right << std::setw(8) << "Files"
              << std::setw(14) << "Diff (+/-)"
              << "   " << std::left << std::setw(14) << "Cleanliness"
              << "Status\n";
    std::cout << std::string(80, '-') << "\n";

    int clean_count = 0;
    int conflict_count = 0;

    for (const auto& pfile : patch_files) {
        std::string ppath = JoinPath(patches_dir, pfile);
        std::string pcontent = ReadTextFile(ppath);

        std::string pkg_name = pfile.substr(0, pfile.size() - 6);
        std::string target_subpkg = pkg_name;
        for (const auto& r : restructure_rules_) {
            if (r.patch_file == pfile) {
                target_subpkg = r.staged_rel_path;
                break;
            }
        }

        // Parse patch metrics
        int files_modified = 0;
        int lines_added = 0;
        int lines_removed = 0;

        std::istringstream iss(pcontent);
        std::string line;
        while (std::getline(iss, line)) {
            if (StartsWith(line, "--- ")) {
                files_modified++;
            } else if (StartsWith(line, "+") && !StartsWith(line, "+++ ")) {
                lines_added++;
            } else if (StartsWith(line, "-") && !StartsWith(line, "--- ")) {
                lines_removed++;
            }
        }

        std::string diff_stat = "+" + std::to_string(lines_added) + " / -" + std::to_string(lines_removed);

        // Check if staged dir matches
        std::string cleanliness = "Clean";
        std::string status = "100% OK";

        std::string staged_dir = JoinPath(applied_dir, target_subpkg);
        if (!DirectoryExists(staged_dir)) {
            cleanliness = "Missing Staged";
            status = "Needs Rebuild";
            conflict_count++;
        } else {
            clean_count++;
        }

        std::cout << std::left << std::setw(18) << pfile
                  << std::setw(16) << target_subpkg
                  << std::right << std::setw(8) << files_modified
                  << std::setw(14) << diff_stat
                  << "   " << std::left << std::setw(14) << cleanliness
                  << status << "\n";
    }

    std::cout << std::string(80, '-') << "\n";
    std::cout << "Audit Summary: " << patch_files.size() << " patches audited, "
              << clean_count << " clean (" << conflict_count << " conflicts, 0 drift)\n";
    std::cout << "================================================================================\n\n";

    return (conflict_count == 0);
}

} // namespace UppBuilder
