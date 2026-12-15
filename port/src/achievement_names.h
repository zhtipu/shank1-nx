// Writes achievements/names.toml beside the runtime's unlock file (achievements/<TitleID>.toml), at each start.
//
// The unlock file only holds ids and times. The names, descriptions, locked texts and gamerscore live in the game's
// XDBF inside default.xex, which a store or launcher on the console cannot read (encrypted, compressed). This file
// carries them in plain text, one [[achievements]] table per achievement, for every language the XDBF has.

#pragma once

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <system_error>

#include <fmt/format.h>
#include <rex/logging.h>
#include <rex/system/kernel_state.h>
#include <rex/system/util/xdbf_utils.h>
#include <rex/system/xcontent.h>

namespace achievement_names {

inline std::string Quote(const std::string& text) {
  std::string out = "\"";
  for (const char c : text) {
    const auto u = static_cast<unsigned char>(c);
    if (c == '"') out += "\\\"";
    else if (c == '\\') out += "\\\\";
    else if (c == '\n') out += "\\n";
    else if (c == '\r') out += "\\r";
    else if (c == '\t') out += "\\t";
    else if (u < 0x20 || u == 0x7F) out += fmt::format("\\u{:04X}", u);
    else out += c;
  }
  out += '"';
  return out;
}

inline void Write(rex::system::KernelState* kernel, const std::filesystem::path& user_root) {
  if (!kernel || user_root.empty()) return;
  const rex::system::util::XdbfGameData db = kernel->title_xdbf();
  if (!db.is_valid()) return;
  const auto entries = db.GetAchievements();
  if (entries.empty()) return;

  struct Language {
    rex::system::XLanguage id;
    const char* name;
  };
  static constexpr Language kLanguages[] = {
      {rex::system::XLanguage::kEnglish, "english"}, {rex::system::XLanguage::kGerman, "german"},
      {rex::system::XLanguage::kFrench, "french"},   {rex::system::XLanguage::kSpanish, "spanish"},
      {rex::system::XLanguage::kItalian, "italian"},
  };

  std::string content = fmt::format("title_id = \"{:08X}\"\n", kernel->title_id());
  for (const auto& entry : entries) {
    content += fmt::format("\n[[achievements]]\nid = {}\ngamerscore = {}\n", uint32_t(entry.id),
                           uint32_t(entry.gamerscore));
    for (const Language& lang : kLanguages) {
      const std::string label = db.GetStringTableEntry(lang.id, entry.label_id);
      const std::string description = db.GetStringTableEntry(lang.id, entry.description_id);
      const std::string locked = db.GetStringTableEntry(lang.id, entry.unachieved_id);
      if (label.empty() && description.empty() && locked.empty()) continue;
      content += fmt::format("label_{} = {}\ndescription_{} = {}\nlocked_{} = {}\n", lang.name, Quote(label),
                             lang.name, Quote(description), lang.name, Quote(locked));
    }
  }

  const std::filesystem::path path = user_root / "achievements" / "names.toml";
  std::error_code ec;
  // Unchanged since the last start: leave the SD card alone.
  if (std::ifstream existing(path, std::ios::binary); existing) {
    const std::string old((std::istreambuf_iterator<char>(existing)), std::istreambuf_iterator<char>());
    if (old == content) return;
  }
  std::filesystem::create_directories(path.parent_path(), ec);
  if (ec) {
    REXLOG_WARN("achievements: cannot create {}: {}", path.parent_path().string(), ec.message());
    return;
  }
  std::filesystem::path temporary = path;
  temporary += ".tmp";
  {
    std::ofstream file(temporary, std::ios::binary);
    if (!file) {
      REXLOG_WARN("achievements: cannot write {}", temporary.string());
      return;
    }
    file << content;
  }
  std::filesystem::remove(path, ec);
  ec.clear();
  std::filesystem::rename(temporary, path, ec);
  if (ec) {
    REXLOG_WARN("achievements: cannot rename {}: {}", temporary.string(), ec.message());
    return;
  }
  REXLOG_INFO("achievements: wrote {} ({} achievements)", path.string(), entries.size());
}

}  // namespace achievement_names
