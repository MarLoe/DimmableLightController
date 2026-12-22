#pragma once

// A release version: "vMAJOR.MINOR.PATCH", e.g. "v1.2.0", as in the git tags
// that release builds are made from.
class Version
{
public:
  // Parses text that is exactly "vMAJOR.MINOR.PATCH". Returns false, and
  // leaves the version unchanged, for anything else, such as a development
  // build's "v1.2.0-3-gabc1234-dirty".
  bool parse(const char *text);

  // True if this version is newer than other.
  bool isNewerThan(const Version &other) const;

private:
  int _major = 0;
  int _minor = 0;
  int _patch = 0;

  static bool parseNumber(const char *&p, int &value);
};
