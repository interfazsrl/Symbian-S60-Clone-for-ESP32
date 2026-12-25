# Snakes · 0.1.2

The game uses the native S3 renderer and stores progress in the app's writable data area.

Build with `python tools/faz_build.py snakes`. The game ID is `ro.interfaz.snakes`. Supply a compatible `resources.ifzs` at the package root. To build a package with its menu icon, run the following commands from the SDK root.

```sh
python tools/faz_package.py example snakes --version 0.1.2 --resources path/to/resources.ifzs --output build/Snakes-0.1.2.faz
python tools/faz_package.py verify build/Snakes-0.1.2.faz
```

See the [SDK guide](../../README.md) for installation.
