#include "Version.h"

#include <ctype.h>

// Hand-written instead of sscanf, which would add ~16 KB of firmware.
bool Version::parse(const char *text)
{
  const char *p = text;
  int major, minor, patch;
  if (*p++ == 'v' &&
      parseNumber(p, major) && *p++ == '.' &&
      parseNumber(p, minor) && *p++ == '.' &&
      parseNumber(p, patch) && *p == '\0')
  {
    _major = major;
    _minor = minor;
    _patch = patch;
    return true;
  }
  return false;
}

bool Version::isNewerThan(const Version &other) const
{
  if (_major != other._major)
    return _major > other._major;
  if (_minor != other._minor)
    return _minor > other._minor;
  return _patch > other._patch;
}

// Parses a run of digits and moves p past it; false if there is none.
bool Version::parseNumber(const char *&p, int &value)
{
  if (!isdigit((unsigned char)*p))
  {
    return false;
  }
  value = 0;
  while (isdigit((unsigned char)*p))
  {
    value = value * 10 + (*p++ - '0');
  }
  return true;
}
