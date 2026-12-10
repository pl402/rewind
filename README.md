# Rewind

[![Tests](https://github.com/pl402/rewind/actions/workflows/test.yml/badge.svg)](https://github.com/pl402/rewind/actions/workflows/test.yml)

[English](#rewind) · [Español](#español)

![Rewind — Time Machine-style snapshot explorer for Restic backups](docs/screenshot.png)

A **Time Machine-style explorer for [Restic](https://restic.readthedocs.io/) backups**:
browse a folder as it was at any point in time, step through snapshots with
`[` and `]`, preview files inline, and restore — locally through the native
file portal, or to a remote server over SSH — always safely.

Built natively for [Omarchy](https://omarchy.org/) with **C++17 + Qt 6 Quick/QML**:
it follows your desktop theme, corner radius and language live, and ships
translated into English, Spanish, Arabic and Danish.

## Features

- **Time travel navigation** — browse snapshot folders normally while stepping
  backward (`[`) and forward (`]`) through snapshots of the same directory.
  Folders that did not exist yet resolve to their nearest parent snapshot.
- **Repository auto-discovery** — finds Restic repositories under
  `/run/media/$USER/Backup/*` and merges them with the ones you configure in
  `~/.config/rewind/repos.json` (local, SFTP and other remote backends).
- **Quick preview** (`Space`) — inspect text/config files, images and
  directory metadata inline, without extracting anything.
- **File version history** (`H`) — scan every snapshot to see when a file
  existed or changed, and jump straight to any version.
- **Global search** (`Ctrl+F` / `/`) — search filenames across the active
  snapshot or all of them, powered by `restic find --json`.
- **Snapshot comparison** (`D`) — added, modified and removed files between
  any two snapshots, with unified `diff -u` inspection.
- **Safe restore** — locally via the `xdg-desktop-portal` directory chooser
  (`Ctrl+R`), or to a remote server over SSH/rsync (`Shift+R`) with a
  **mandatory `--dry-run` preview first**, `.bak.<timestamp>` backups of
  overwritten files, and never a `--delete` flag.
- **Retention & cleanup** (`P`) — semi-automatic `restic forget`/`prune`
  policies with a live progress bar, stale-lock recovery before cleanup, and
  an optional low-impact throttling mode for production servers.

## Installation

All four methods install the same files: the `rewind` binary, the desktop entry and the icon. Packages and AppImages are published on the [Releases](https://github.com/pl402/rewind/releases) page.

**Script (any distro)** — detects your distribution, installs the matching package, and falls back to the AppImage elsewhere:

```sh
curl -fsSL https://raw.githubusercontent.com/pl402/rewind/main/install.sh | bash
```

Set `REWIND_VERSION=v0.1.0` to pin a release, and run `bash install.sh --uninstall` to remove it.

**Arch / Omarchy** — the [`PKGBUILD`](PKGBUILD) at the repository root builds the package with makepkg:

```sh
git clone https://github.com/pl402/rewind.git && cd rewind && makepkg -si
```

On Omarchy the package is published through `omarchy-pkgs`: copy the PKGBUILD to `omarchy-pkgs/pkgbuilds/rewind/PKGBUILD`.

**AppImage (any distro)** — download `rewind-<tag>-x86_64.AppImage` from Releases, make it executable and run it:

```sh
chmod +x rewind-*-x86_64.AppImage && ./rewind-*-x86_64.AppImage
```

**DEB / RPM** — download the package from Releases and install it with your package manager:

```sh
sudo apt install ./rewind_*.deb     # Debian, Ubuntu
sudo dnf install ./rewind-*.rpm     # Fedora, RHEL
```

## Requirements

- CMake ≥ 3.21 and a C++17 compiler
- Qt 6 (Core, Gui, Network, Qml, Quick, QuickControls2, DBus, Concurrent, Test)
- [`restic`](https://restic.readthedocs.io/) in `PATH`
- `rsync` + SSH access for remote restore; `xdg-desktop-portal` for the local restore chooser

## Build, test & install

```bash
./bin/build                                    # configure + build into build/
./bin/test                                     # build + run the Qt Test suite (offscreen)
cmake --install build --prefix ~/.local        # install binary, .desktop entry and icon
```

## Configuration — `~/.config/rewind/repos.json`

```json
[
  {
    "id": "www",
    "name": "Example website",
    "repoPath": "/run/media/<user>/Backup/www",
    "passwordFile": "/home/<user>/.config/rewind/www.pass",
    "sshTarget": "user@example.com",
    "remoteBasePath": "",
    "useSudo": false
  }
]
```

Leave `passwordFile` empty to be prompted for the repository password at
runtime (via `RESTIC_PASSWORD_FILE` when set). Repositories added from the UI
(`Ctrl+,`) are saved to the same file.

## Keyboard shortcuts

| Key           | Action                                        |
| :------------ | :-------------------------------------------- |
| `Up` / `Down` | Move selection                                |
| `Return`      | Open folder / toggle preview                  |
| `Backspace`   | Parent folder                                 |
| `[` / `]`     | Older / newer snapshot                        |
| `Space`       | Quick preview                                 |
| `H`           | File version history                          |
| `D`           | Compare snapshots                             |
| `P`           | Retention & cleanup (`restic forget`/`prune`) |
| `Ctrl+F` / `/`| Global search                                 |
| `Ctrl+R`      | Restore to local folder                       |
| `Shift+R`     | Restore to remote server                      |
| `O`           | Open externally (`xdg-open`)                  |
| `Ctrl+,`      | Manage repositories                         |
| `?`           | Keyboard shortcuts overlay                    |
| `Q`           | Quit                                          |

## License

MIT — see [LICENSE](LICENSE).

---

## Español

Un **explorador estilo Time Machine para respaldos de [Restic](https://restic.readthedocs.io/)**:
navega una carpeta tal como era en cualquier momento, avanza y retrocede entre
snapshots con `[` y `]`, previsualiza archivos en línea y restaura —localmente
mediante el portal de archivos nativo, o a un servidor remoto por SSH— siempre
de forma segura.

Hecho nativamente para [Omarchy](https://omarchy.org/) con **C++17 + Qt 6 Quick/QML**:
sigue el tema, el radio de esquinas y el idioma de tu escritorio en vivo, y viene
traducido al inglés, español, árabe y danés.

### Características

- **Navegación en el tiempo** — explora carpetas de snapshots normalmente
  mientras retrocedes (`[`) y avanzas (`]`) entre snapshots del mismo
  directorio. Las carpetas que aún no existían se resuelven al snapshot de su
  ancestro más cercano.
- **Autodescubrimiento de repositorios** — encuentra los repositorios Restic
  bajo `/run/media/$USER/Backup/*` y los combina con los que configures en
  `~/.config/rewind/repos.json` (locales, SFTP y otros backends remotos).
- **Previsualización rápida** (`Space`) — inspecciona archivos de texto/config,
  imágenes y metadatos de directorios en línea, sin extraer nada.
- **Historial de versiones de un archivo** (`H`) — escanea todos los snapshots
  para ver cuándo existió o cambió un archivo y salta directo a cualquier versión.
- **Búsqueda global** (`Ctrl+F` / `/`) — busca nombres de archivo en el snapshot
  activo o en todos, con `restic find --json`.
- **Comparación de snapshots** (`D`) — archivos agregados, modificados y
  eliminados entre dos snapshots cualesquiera, con inspección `diff -u`.
- **Restauración segura** — local vía el selector de directorio de
  `xdg-desktop-portal` (`Ctrl+R`), o a un servidor remoto por SSH/rsync
  (`Shift+R`) con **vista previa `--dry-run` obligatoria**, respaldos
  `.bak.<marca-de-tiempo>` de los archivos sobrescritos y sin usar nunca `--delete`.
- **Retención y limpieza** (`P`) — políticas semiautomáticas de `restic
  forget`/`prune` con barra de progreso en vivo, recuperación de locks
  obsoletos antes de limpiar y un modo opcional de throttling de bajo impacto
  para servidores en producción.

### Instalación

Los cuatro métodos instalan los mismos archivos: el binario `rewind`, la entrada de escritorio y el icono. Los paquetes y AppImages se publican en la página de [Releases](https://github.com/pl402/rewind/releases).

**Script (cualquier distro)** — detecta tu distribución, instala el paquete correspondiente y, en otros casos, recurre al AppImage:

```sh
curl -fsSL https://raw.githubusercontent.com/pl402/rewind/main/install.sh | bash
```

Define `REWIND_VERSION=v0.1.0` para fijar una versión, y ejecuta `bash install.sh --uninstall` para desinstalar.

**Arch / Omarchy** — el [`PKGBUILD`](PKGBUILD) de la raíz del repositorio compila el paquete con makepkg:

```sh
git clone https://github.com/pl402/rewind.git && cd rewind && makepkg -si
```

En Omarchy el paquete se publica a través de `omarchy-pkgs`: copia el PKGBUILD a `omarchy-pkgs/pkgbuilds/rewind/PKGBUILD`.

**AppImage (cualquier distro)** — descarga `rewind-<tag>-x86_64.AppImage` desde Releases, hazlo ejecutable y ábrelo:

```sh
chmod +x rewind-*-x86_64.AppImage && ./rewind-*-x86_64.AppImage
```

**DEB / RPM** — descarga el paquete desde Releases e instálalo con tu gestor de paquetes:

```sh
sudo apt install ./rewind_*.deb     # Debian, Ubuntu
sudo dnf install ./rewind-*.rpm     # Fedora, RHEL
```

### Requisitos

- CMake ≥ 3.21 y un compilador C++17
- Qt 6 (Core, Gui, Network, Qml, Quick, QuickControls2, DBus, Concurrent, Test)
- [`restic`](https://restic.readthedocs.io/) en el `PATH`
- `rsync` + acceso SSH para restauración remota; `xdg-desktop-portal` para el selector local

### Compilar, probar e instalar

```bash
./bin/build                                    # configura y compila en build/
./bin/test                                     # compila y corre la suite de pruebas Qt (offscreen)
cmake --install build --prefix ~/.local        # instala binario, acceso .desktop e icono
```

### Configuración — `~/.config/rewind/repos.json`

```json
[
  {
    "id": "www",
    "name": "Sitio web de ejemplo",
    "repoPath": "/run/media/<usuario>/Backup/www",
    "passwordFile": "/home/<usuario>/.config/rewind/www.pass",
    "sshTarget": "usuario@ejemplo.com",
    "remoteBasePath": "",
    "useSudo": false
  }
]
```

Deja `passwordFile` vacío para que se te pida la contraseña del repositorio en
tiempo de ejecución (vía `RESTIC_PASSWORD_FILE` cuando está definida). Los
repositorios agregados desde la interfaz (`Ctrl+,`) se guardan en el mismo archivo.

### Atajos de teclado

| Tecla         | Acción                                            |
| :------------ | :------------------------------------------------ |
| `Up` / `Down` | Mover la selección                                |
| `Return`      | Abrir carpeta / alternar previsualización         |
| `Backspace`   | Carpeta padre                                     |
| `[` / `]`     | Snapshot anterior / posterior                     |
| `Space`       | Previsualización rápida                           |
| `H`           | Historial de versiones del archivo                |
| `D`           | Comparar snapshots                                |
| `P`           | Retención y limpieza (`restic forget`/`prune`)    |
| `Ctrl+F` / `/`| Búsqueda global                                   |
| `Ctrl+R`      | Restaurar a carpeta local                         |
| `Shift+R`     | Restaurar a servidor remoto                       |
| `O`           | Abrir externamente (`xdg-open`)                   |
| `Ctrl+,`      | Administrar repositorios                          |
| `?`           | Ayuda de atajos de teclado                        |
| `Q`           | Salir                                             |

### Licencia

MIT — consulta [LICENSE](LICENSE).
