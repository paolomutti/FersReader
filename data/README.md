# data

Put raw `.frd` files from the DT5215 here, e.g.:

```sh
../bin/fersreader --input-dir . --ext .frd
```

`make testdata` generates a synthetic `sample_timing.frd` (4 links, timing
mode) used by `make test`. Generated outputs (`*.dat`, `plot/*.plt`,
`plot/*.png`) are also written here.
