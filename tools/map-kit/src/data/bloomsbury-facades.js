// @ts-check
import { frontageMaterial as finish } from './map-assets.js';

// Bay width in metres. Roofs and wall colours continue around corners.
export const facades = {
  terrace: {
    brick:['#917059','#a6886b','#916751','#ac8e6c','#937a60','#a57c5e'],
    base:'#d8cbb6', cornice:'#e9ddc7', roof:'#59616b', bay:2.27,
    upper:finish.sash, lower:finish.rusticated,
  },
  court: {
    brick:['#a0513c','#af624a','#954835','#a85a43','#b87353'],
    base:'#c2ac90', cornice:'#e2cba7', roof:'#535862', bay:2.83,
    upper:finish.roundHead, lower:finish.arcade,
  },
  stone: {
    brick:['#ddd2bf','#c9b99f','#c5b597','#d1c2a8'],
    base:'#c8bcaa', cornice:'#f0e4cf', roof:'#87857f', bay:3.06,
    upper:finish.stone, lower:finish.arcade,
  },
  postwar: {
    brick:['#ad9a81','#9e8570','#ab755f','#b89775'],
    base:'#837870', cornice:'#d4c8b7', roof:'#747779', bay:3.25,
    upper:finish.gallery, lower:finish.steel,
  },
  glass: {
    brick:['#688996','#92a8ad','#46747d','#72858c'],
    base:'#566572', cornice:'#b3bec0', roof:'#6c7179', bay:2.32,
    upper:finish.curtainWall, lower:finish.steel,
  },
};

export const doorPaint=['#223c37','#692f2d','#233845','#273b4b','#374541','#702b36'];
// Generic fascia lettering, independent of the real occupants of each unit.
export const shopfronts = [
  ['B O O K S','#213f3c'], ['C O F F E E','#793735'], ['F L O W E R S','#355459'],
  ['B A K E R Y','#96482e'], ['O P T I C I A N','#2a405b'], ['G R O C E R','#365443'],
  ['T E A   R O O M','#8d5739'], ['S T A T I O N E R S','#403644'],
];
export const shoppingStreet = /^(Tottenham Court Road|Goodge Street|Warren Street|Charlotte Street|Store Street|Marchmont Street|Judd Street|Tavistock Place|Southampton Row|Theobalds Road|Fitzroy Street|Great Portland Street|Drummond Street|Lamb's Conduit Street)$/i;

// Local frames from the projected OSM rings. The stepped silhouette and
// colonnade are visual details over the original collision footprints.
export const londonLandmarks = {
  // https://www.london.ac.uk/about/history/history-senate-house
  senate:{id:-11948662,x:294.2,z:327.2,yaw:.598,steps:[[13.2,54,34],[12.8,45,47],[12.2,36,57],[10.4,27,64]]},
  // https://historicengland.org.uk/listing/the-list/list-entry/1130404
  museum:{id:-177044,x:469.2,z:576.7,yaw:.609},
  // https://www.bt.com/bt-plc/assets/documents/about-bt/our-history/bt-archives/information-sheets-and-timelines/bt-tower.pdf
  telecom:{id:5022282},
  cruciform:{id:863409196,x:-118.5,z:-27.1,yaw:2.141},
};
