// @ts-check
// Units are metres. Keep cells aligned across refreshes, including the coarse mips.
export const lightingField = Object.freeze({
  rainLight:.88, rainLines:736, span: 256, probeEdge:256, snap: 64, verticalRange: 128, edge: {off:256, auto:512, full:1024},
  lift: 16, refresh: 52, heightMargin: 32,
});

// Keep a return band wider than the camera visibility reuse radius.
export const canopyLod = Object.freeze({ enter:110, leave:94, maxGroupWidth:144, minColumns:4, minRows:2, ringScale:.52, minSaving:.24 });

export const mapLod = Object.freeze({
  foliage:canopyLod,
  solid:{enter:162,leave:138,maxGroupWidth:160,width:.135,minSaving:.26},
  ground:{enter:196,leave:168,maxGroupWidth:288,minSaving:.10},
  referenceFocal:900,
});

// 64 × 64 × 16 probes in a 4 × 4 texture atlas. Bricks are built once per map.
export const radianceGrid=Object.freeze({
  // Yuehai P6 uses 7,989 bricks and Bloomsbury P6 uses 7,781. Allocate on demand up to 16 MiB.
  cell:4, width:64, slices:16, columns:4, brick:8, maxBricks:8192,
  heightSnap:16, maxSamples:4000000, maxEdgeSteps:64,
});
