// @ts-check
// Register the offline release copy before constructing the first rider.
import taiTam from './maps/packs/tai-tam-tuk.json' with { type: 'json' };
import { registerBundledMapPackage } from './map-packages.js';

registerBundledMapPackage(taiTam);
