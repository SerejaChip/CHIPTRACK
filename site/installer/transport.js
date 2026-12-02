import {Updater} from './vendor/fm1ota.js';
import {RELEASE} from './release.js?v=20261202grid1';
export class SelectedUpdater extends Updater{
 constructor(access,selected,log){super(access,log);this.selected=selected;this.classic=true;this.setNames(['chiptrack']);}
 askable(name){return name===this.selected()||(!!this.baseline&&!this.baseline.has(name)&&this.usual(name));}
 async findAny(filter){return this.find(filter);}
 async write(device,image,step){
  if(device.id.text!==RELEASE.loader){device.link.close();throw Error('Unexpected loader identity. Transfer stopped before writing. Reconnect in normal mode.');}
  return super.write(device,image,step);
 }
}
