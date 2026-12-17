# Maps

Wild OS Maps (`org.wildos.Maps`): OpenStreetMap on the phone, offline
first. The engine is [CoMaps](https://codeberg.org/comaps/comaps)
(Apache-2.0), the community fork of Organic Maps: its C++ core draws the
map, searches it and routes cars, people on foot and bicycles from map
files on the phone. Everything on screen is Wild OS's own, in QML with
Wild.Ui. Why CoMaps and not Pure Maps, GNOME Maps or MapLibre: D72 in
docs/decisions.md.

| Part | Where |
|------|-------|
| Map item: drape (CoMaps' renderer) drawn into Qt Quick | `src/mapview.*`, `src/glframes.*` |
| Search, place card, routes, guidance, saved places, offline regions | `src/maps.*` |
| Spoken directions (eSpeak NG, bundled) | `src/speech.*` |
| Development-only simulated position | `src/devlocation.*` |
| Screens | `qml/` |
| Engine build, pinned commit, Wild OS patch | `core/` |
| Build container | `build-env/Containerfile` |

## Building

The engine is too big to build twice for every bundle (wild-app-repo builds
each app twice to check reproducibility), so it is built once into a
checkout outside the repository, and the app links its static libraries.

```sh
docker build -t wild-maps-build:dev apps/maps/build-env
docker run --rm -v $PWD:/src -v $HOME/wildmaps:/wildmaps -w /src wild-maps-build:dev \
    apps/maps/core/build-core.sh /wildmaps/comaps   # 4 jobs: about 30 minutes, 3 GB
docker run --rm -v $PWD:/src -v $HOME/wildmaps:/wildmaps -w /src \
    -e WILD_MAPS_CORE=/wildmaps/comaps wild-maps-build:dev sh -c '
    tools/wild-app-repo build --out build/maps/stage --badges apps/badges.json apps/maps &&
    tools/wild-app-repo publish --site SITE --channel stable --key KEY --cert CERT build/maps/stage'
```

The engine's libraries hold link-time-optimisation code, so the app's
final link runs LTO over the engine (four jobs, about four minutes).

Release bundles must add `-DWILD_MAPS_DEV_LOCATION=OFF`; the development
build keeps the simulated position, which stays off unless the file
`~/.dev-simulated-location` exists in the app's data directory
(`~/.local/share/wildos/app-data/org.wildos.Maps/`), and shows a banner
whenever it is on.

## Map data

Maps are downloaded from `cdn-fi-1.comaps.app`, a CoMaps mirror that keeps
no access logs and carries the update metadata, set as CoMaps' custom
server so the metaserver (which looks up each phone's country) is never
asked. Wild OS should mirror the files itself before release (D72).
