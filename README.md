# json-format

CLI tool: pretty-print JSON from stdin or a file. Output indent configurable, compact mode, exit codes.

## Build (Windows, MSVC)
```
cmd /c build_all.bat
```

## Usage
```
json-format file.json
echo {"a":1} | json-format --indent 4
echo {"a":1} | json-format --compact
```

## License
MIT
