// What `qge blender` gives to Baku: it opens a .blend or runs a script, and exports what is there then. It does for Baku what run.py does for
// Blender, and says it in the same words, in the file said.txt.
import { file, blend, target } from './job.js';

const said = [], tell = (what) => said.push(...String(what).split('\n'));
const own = file.replace(/[.*+?^${}()|[\]\\]/g, '\\$&');

async function main() {
  if (blend) await ba.session.open({ path: file });
  else {
    await ba.session.reset({});                     // a new session has the cube of Blender in it
    const show = (w) => typeof w === 'string' ? w : JSON.stringify(w) ?? String(w);
    console.log = (...words) => words.map(show).join(' ').split('\n').forEach((line) => tell('QGE SAY ' + line));
    try {
      await import(file);              // a bare name is looked for in the folder of the script
      (await import('./qge.js')).finish();
    } catch (error) {
      const line = new RegExp(own + ':(\\d+)').exec(String(error?.stack ?? '') + '\n' + String(error?.message ?? ''));
      const what = String(error?.message ?? error).split('\n')[0] || 'no text';
      return tell(`QGE ERROR ${line ? line[1] : 0}: ${error?.name ?? 'Error'}: ${what}`);
    }
  }
  const shown = Array.from(bpy.context.scene.objects).filter((o) => !o.hide_render);        // what a cut-out is made with is hidden, and is no part of it
  const things = shown.filter((o) => ['MESH', 'CURVE', 'SURFACE', 'META', 'FONT'].includes(o.type));
  if (!things.length) return tell('QGE ERROR 0: there is nothing to see in it: no mesh, no curve');
  if (bpy.context.object && bpy.context.object.mode !== 'OBJECT') bpy.ops.object.mode_set({ mode: 'OBJECT' });
  await ba.asset.export({ path: target, format: 'GLB', objects: shown.map((o) => o.name) });
  tell(`QGE DONE ${things.length} object${things.length === 1 ? '' : 's'}`);
}

await main();
fs.write('said.txt', said.join('\n') + '\n');
