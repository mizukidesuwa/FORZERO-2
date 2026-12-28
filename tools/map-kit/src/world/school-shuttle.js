// @ts-check
import { Shape } from '../core/shape.js';
import { emitCampusCommuter } from './assets/index.js';
/** Single passenger mesh, independent of the ambient traffic index. */
export function shuttleShape() {
  const shape=new Shape();
  emitCampusCommuter({kind:'shuttle',paint:'#1a978c',detail:true},{shape});
  return shape;
}
