#pragma once
// Default (not protected) visibility: Qt's Q_DECL_EXPORT becomes "protected" under -mno-direct-extern-access,
// which executables built with direct extern access cannot bind to.
#define SHELFKIT_EXPORT __attribute__((visibility("default")))
