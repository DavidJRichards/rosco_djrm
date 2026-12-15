# rosco_djrm
![boards](images/rosco_djrm.png)

## disasm

rework of [68kDissasembler](https://github.com/sarnau/68kDisassembler) for Rosco

[readme](software/disasm/readme.md)

[symbols](software/disasm/symbols.md)

[constants](software/disasm/constants.md)

## memmon

Some handy machine code monitor type tools

[memmon](software/memmon/memmon.md)

[debug](software/memmon/debug.md)

## exptest

A simple utilit using the features of the expansion, logs time and temperature to eeprom.

[exptest](software/exptest/readme.md)

Both utilities share a common library to access the expansion hardware in the rosco_hw directory.

[rosco_hw](software/rosco_hw)

## Expnsion board hardware

### Schematic

![schematic](images/hardware_schematic_v2.svg)

### Prototype 

![prototype](images/prototype.png)

[hardware](hardware.md)

### pld files

[io](pld/io)

[par](pld/par)

## mmu explore

program to explore 68030 memory management

[mmu_explore](software/mmu_explore/mmu_readme.md)

[mmu_quickref](software/mmu_explore/mmu_quickref.md)

## kemojo keyboard

TSR program to integrate PS/2 to serial keyboard adapter into Rosco shell programs

[kemojo_ikbd](software/kemojo_ikbd/readme.md)


## xview picture viewer

viewer for raw images converted using python script

![woodcut](software/xview/woodcut.png)

[readme](software/xview/readme.md)
