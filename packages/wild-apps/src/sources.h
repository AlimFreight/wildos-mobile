#pragma once

#include <QStringList>

// The repositories ("sources" in the Store) the person adds and removes
// themselves (docs/custom-repos.md):
//
//   wild-apps repo list                  every repository on the phone
//   wild-apps repo inspect URL [--channel C]
//                                        what a site says it is, checked
//   wild-apps repo add URL [--channel C] [--fingerprint F]...
//   wild-apps repo remove NAME
//
// A site describes itself in URL/wild-repo.json. Nothing in that file is
// trusted on its word: the person checks the root key's fingerprint
// against what the publisher gave them, the channel index must verify
// against that root before anything is saved, and from then on every
// index must verify against the pinned root, as for Wild OS's own.
namespace Sources {
int run(const QStringList &args);
}
