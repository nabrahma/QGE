"""What `qge blender` starts inside of Blender: python run.py <file> <new .glb>. It opens a .blend or runs a script, and exports what is there
then. Every mistake is one line with file and line, which Blender by itself hides between a hundred others and forgets in its exit code."""
import builtins
import os
import runpy
import sys
import traceback

import bpy

HERE = os.path.dirname(os.path.abspath(__file__))


real_print = print


def tell(*words, **more):
    """What a script prints reaches the person who called it, apart from what Blender says."""
    real_print("\nQGE SAY " + " ".join(str(w) for w in words).replace("\n", "\nQGE SAY "), flush=True)


def place(error, file):
    """The last line of the person's own file that the error went through."""
    line = 0
    if isinstance(error, SyntaxError) and error.filename and os.path.abspath(error.filename) == file:
        return error.lineno or 0
    for frame in traceback.extract_tb(error.__traceback__):
        if os.path.abspath(frame.filename) == file:
            line = frame.lineno
    return line


def main(file, target):
    file = os.path.abspath(file)
    if file.lower().endswith(".blend"):
        bpy.ops.wm.open_mainfile(filepath=file, load_ui=False, use_scripts=False)     # what is in it is a picture and no program
    else:
        bpy.ops.wm.read_factory_settings(use_empty=True)
        sys.dont_write_bytecode = True
        sys.path[:0] = [HERE, os.path.dirname(file)]
        builtins.print = tell
        try:
            runpy.run_path(file, run_name="__main__")
        except (Exception, SystemExit) as error:
            if not (isinstance(error, SystemExit) and not error.code):
                what = str(error).strip().replace("\n", " ") or "no text"
                real_print(f"\nQGE ERROR {place(error, file)}: {type(error).__name__}: {what}", flush=True)
                return 1
        builtins.print = real_print
        import qge
        qge.finish()
    things = [o for o in bpy.context.scene.objects if o.type in {"MESH", "CURVE", "SURFACE", "META", "FONT"} and not o.hide_render]
    if not things:
        real_print("\nQGE ERROR 0: there is nothing to see in it: no mesh, no curve", flush=True)
        return 1
    if bpy.context.object and bpy.context.object.mode != "OBJECT":
        bpy.ops.object.mode_set(mode="OBJECT")
    bpy.ops.export_scene.gltf(filepath=target, export_format="GLB", export_apply=True,
                              use_renderable=True)      # what a cut-out is made with is hidden, and is no part of it
    many = "" if len(things) == 1 else "s"
    real_print(f"\nQGE DONE blender {bpy.app.version_string}, {len(things)} object{many}", flush=True)
    return 0


if __name__ == "__main__":
    words = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else sys.argv[1:]
    code = 1
    os.dup2(1, 2)       # one stream, so that nothing of Blender gets past `qge blender`
    try:
        code = main(words[0], words[1])
    except Exception as failure:  # Blender itself, for instance a file of a newer version
        real_print("\nQGE ERROR 0: " + str(failure).strip().replace("\n", " "), flush=True)
    sys.stdout.flush()
    os._exit(code)      # Blender would say 0 whatever happened
