#pragma once
#include <QUrl>
#include <QVariantList>

// The account picture, for Setup Assistant and Settings > Users & Groups.
namespace UserPicture {
// Pictures to pick from: the asset pack's user-pictures (and the raw ~/apple-assets copy), or, when there are none, Shelf's own
// (data/pictures), or Plasma's avatars. [{name, url}] sorted by name, one per name.
QVariantList available();
// Square-crops the image and saves it as ~/.face.icon (login screen) and ~/.face (KDE); files Shelf didn't write are
// copied to ~/.local/share/shelf/backup/ first.
bool save(const QUrl &source);
}
