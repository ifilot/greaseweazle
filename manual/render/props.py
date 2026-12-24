# SPDX-FileCopyrightText: 2026 Ivo Filot <ivo@ivofilot.nl>
# SPDX-License-Identifier: GPL-3.0-or-later
"""Parts of the drawings without a CAD model, built from boxes and cylinders in
Blender: a 3.5-inch floppy drive with a disk halfway in, and a laptop. Imported
by scene.py. All sizes in mm; both are pictograms, not models of a real product.
"""
import math

import bmesh
import bpy
from mathutils import Matrix, Vector


class Builder:
    """Makes meshes in one collection, painted with scene.py's materials."""

    def __init__(self, material, coll, nolines, parent):
        self.material, self.coll, self.nolines, self.parent = material, coll, nolines, parent
        self.objects = []

    def _link(self, name, mesh, grey, shade, lines, matrix, bevel):
        obj = bpy.data.objects.new(name, mesh)
        (self.coll if lines else self.nolines).objects.link(obj)
        obj.parent = self.parent
        obj.matrix_parent_inverse = Matrix.Identity(4)
        obj.matrix_basis = matrix
        mesh.materials.append(self.material(grey, shade))
        if bevel:
            mod = obj.modifiers.new("bevel", "BEVEL")
            mod.width, mod.segments, mod.limit_method = bevel, 3, "ANGLE"
        self.objects.append(obj)
        return obj

    def boxes(self, name, boxes, grey, shade=True, lines=True, matrix=None, bevel=0.0):
        """One mesh of axis-aligned boxes ((x0, x1), (y0, y1), (z0, z1))."""
        bm = bmesh.new()
        for (x0, x1), (y0, y1), (z0, z1) in boxes:
            geom = bmesh.ops.create_cube(bm, size=1.0)["verts"]
            bmesh.ops.scale(bm, vec=(x1 - x0, y1 - y0, z1 - z0), verts=geom)
            bmesh.ops.translate(bm, vec=((x0 + x1) / 2, (y0 + y1) / 2, (z0 + z1) / 2), verts=geom)
        mesh = bpy.data.meshes.new(name)
        bm.to_mesh(mesh)
        bm.free()
        return self._link(name, mesh, grey, shade, lines, matrix or Matrix.Identity(4), bevel)

    def cylinder(self, name, base, axis, radius, length, grey, shade=True, lines=True,
                 matrix=None, segments=48):
        """A cylinder from base along axis (a unit vector), radius and length."""
        bm = bmesh.new()
        bmesh.ops.create_cone(bm, cap_ends=True, segments=segments, radius1=radius,
                              radius2=radius, depth=length)
        bmesh.ops.translate(bm, vec=(0, 0, length / 2), verts=bm.verts)
        rot = Vector((0, 0, 1)).rotation_difference(Vector(axis)).to_matrix().to_4x4()
        bmesh.ops.transform(bm, matrix=Matrix.Translation(base) @ rot, verts=bm.verts)
        mesh = bpy.data.meshes.new(name)
        bm.to_mesh(mesh)
        bm.free()
        return self._link(name, mesh, grey, shade, lines, matrix or Matrix.Identity(4), 0.0)

    def prism(self, name, profile, x0, x1, grey, shade=True, bevel=0.0, axis="x"):
        """Extrude a profile from x0 to x1: a (y, z) profile along X, or with
        axis 'y' an (x, z) profile along Y."""
        bm = bmesh.new()
        if axis == "x":
            ring0 = [bm.verts.new((x0, y, z)) for y, z in profile]
            ring1 = [bm.verts.new((x1, y, z)) for y, z in profile]
        else:
            ring0 = [bm.verts.new((x, x0, z)) for x, z in profile]
            ring1 = [bm.verts.new((x, x1, z)) for x, z in profile]
        bm.faces.new(list(reversed(ring0)))
        bm.faces.new(ring1)
        n = len(profile)
        for i in range(n):
            j = (i + 1) % n
            bm.faces.new((ring0[i], ring0[j], ring1[j], ring1[i]))
        bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
        mesh = bpy.data.meshes.new(name)
        bm.to_mesh(mesh)
        bm.free()
        return self._link(name, mesh, grey, shade, True, Matrix.Identity(4), bevel)


def build_drive(b):
    """A 3.5-inch drive, 101.6 x 146 x 25.4 mm, its front to -Y."""
    b.boxes("chassis", [((0, 101.6), (4, 146), (0, 25.4))], 0.88, bevel=0.6)
    b.boxes("bezel", [((-0.4, 102), (0, 4), (-0.4, 25.8))], 1.0, bevel=0.6)
    b.boxes("slot", [((4, 97.6), (-0.15, 0), (15.2, 20.2))], 0.35, shade=False)
    b.boxes("eject", [((80, 92), (-3, 0), (5, 10))], 0.75, bevel=0.4)
    b.boxes("light", [((10, 14), (-0.3, 0), (6, 8.5))], 0.4, shade=False)
    # the disk goes in with its shutter first, so its label faces the user
    b.boxes("disk", [((5.8, 95.8), (-52, 2), (16, 19.3))], 0.55, bevel=0.4)
    b.boxes("label", [((15, 86), (-51, -8), (19.3, 19.4))], 1.0)
    b.boxes("lines", [((21, 80), (y, y + 0.7), (19.4, 19.45)) for y in (-40, -31, -22)], 0.6,
            shade=False, lines=False)


def build_laptop(b):
    b.boxes("base", [((0, 300), (0, 205), (0, 13))], 1.0, bevel=3)
    b.boxes("keyplate", [((22, 278), (88, 190), (13, 13.5))], 0.82)
    keys = [((24.5 + c * 18, 24.5 + c * 18 + 15), (93 + r * 18.5, 93 + r * 18.5 + 14), (13.5, 15))
            for r in range(5) for c in range(14)]
    b.boxes("keys", keys, 1.0)
    b.boxes("touchpad", [((105, 195), (18, 76), (13, 13.4))], 0.9)

    tilt = Matrix.Translation((0, 200, 13)) @ Matrix.Rotation(math.radians(-16), 4, "X")
    b.boxes("lid", [((0, 300), (0, 7), (0, 200))], 1.0, matrix=tilt, bevel=3)
    b.boxes("screen", [((12, 288), (-0.4, 0), (14, 188))], 0.35, shade=False, matrix=tilt)
    # a file window on the screen: a title bar, icons and names
    b.boxes("window", [((40, 260), (-0.7, -0.4), (40, 170))], 1.0, shade=False, matrix=tilt)
    b.boxes("titlebar", [((40, 260), (-0.9, -0.7), (158, 170))], 0.6, shade=False, matrix=tilt)
    rows = list(range(132, 44, -18))
    b.boxes("icons", [((52, 64), (-0.9, -0.7), (z, z + 10)) for z in rows], 0.55, shade=False,
            matrix=tilt)
    b.boxes("names", [((72, 72 + w), (-0.9, -0.7), (z + 3, z + 7))
                      for z, w in zip(rows, (120, 90, 140, 70, 110))], 0.75, shade=False,
            matrix=tilt)
