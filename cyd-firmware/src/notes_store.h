// Notizen-Speicher (NVS). Wird von der Notizen-App und der Browser-Seite genutzt.
#pragma once
#include <string>

namespace notes {
const int MAX = 40;
const int MAX_LEN = 1500;
void load();
int count();
const std::string& text(int i);
int color(int i);
void set(int i, const std::string& t);
void setColor(int i, int c);
int add(const std::string& t);  // liefert Index oder -1
void remove(int i);
std::string title(int i);  // erste Zeile
}  // namespace notes
