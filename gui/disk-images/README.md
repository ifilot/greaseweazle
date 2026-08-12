# Included disk-image library

The directory structure becomes the cascading menu under **Write a disk →
Image library**. For example:

```text
disk-images/
├── MS-DOS/
│   ├── 3.30/
│   ├── 5.00/
│   └── 6.22/
└── Applications/
    └── Borland Turbo C++/
        └── 3.0/
```

GreaseGUI detects common media geometry from the FAT boot-sector parameters
and file size. Menu entries receive a distinct 3.5-inch or 5.25-inch icon and
show their density and capacity. Recognized filename extensions are `.adf`,
`.img`, `.ima`, `.st`, and `.scp`.

The build copies this directory beside the executable. The Windows packaging
script includes it in both the portable ZIP and NSIS installer.

Only add images whose licenses permit redistribution. Add the corresponding
license or attribution files alongside an image when required. The presence of
an image here does not grant redistribution rights to its software contents.
