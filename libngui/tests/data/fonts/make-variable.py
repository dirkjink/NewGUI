# SPDX-FileCopyrightText: 2026 The NewGUI Authors
#
# SPDX-License-Identifier: MIT

# Builds tests/data/fonts/VariableTest-Subset.ttf (see README.md): two letters
# of the variable Noto Sans, with its weight axis and the named instances of
# the normal width, under a family name of its own.
#
# Usage: make-variable.py <NotoSans[wdth,wght].ttf> <output>
import sys

from fontTools import subset
from fontTools.ttLib import TTFont
from fontTools.varLib import instancer

FAMILY = "NGUI Variable Test"

source, output = sys.argv[1:]
font = instancer.instantiateVariableFont(TTFont(source), {"wdth": 100})
options = subset.Options()
options.name_IDs = ["*"]
options.name_languages = ["*"]
options.layout_features = []
options.notdef_outline = True
subsetter = subset.Subsetter(options)
subsetter.populate(text="Am")
subsetter.subset(font)

names = font["name"]
for record in list(names.names):
    if record.nameID in (1, 16):
        record.string = FAMILY
    elif record.nameID in (3, 4):
        record.string = FAMILY + " Regular"
    elif record.nameID == 6:
        record.string = "NGUIVariableTest-Regular"
    elif record.nameID == 25:
        record.string = "NGUIVariableTest"
font.save(output)
for number, instance in enumerate(font["fvar"].instances, 1):
    print(number, names.getDebugName(instance.subfamilyNameID),
          instance.coordinates)
