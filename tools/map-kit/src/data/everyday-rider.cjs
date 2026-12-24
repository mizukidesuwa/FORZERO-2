// @ts-check
// Published shared-rider-v1 declaration, in metres. Its hash identifies existing saves and ghosts.
// The built-in trail kit and its articulated limbs are authored in rider-skin-trail.js.
module.exports = {
  "schemaVersion": 1,
  "id": "everyday-rider",
  "label": "通勤骑手",
  "class": "model",
  "rig": "shared-rider-v1",
  "palette": {
    "shirt": "#f3f4f6",
    "pants": "#2e3d59",
    "skin": "#f6d7c4",
    "hair": "#433447",
    "lips": "#e2888e",
    "socks": "#f5f4f0",
    "shoe": "#d46470"
  },
  "proportions": {
    "heightScale": 1,
    "bodyWidthScale": 1,
    "bodyDepthScale": 1,
    "headWidthScale": 1,
    "headHeightScale": 1,
    "limbRadiusScale": 1,
    "handScale": 1,
    "footScale": 1,
    "neckWidthScale": 1,
    "neckLengthScale": 0.08
  },
  "headMode": "separate",
  "limbMode": "full",
  "animationProfile": "seated-soft",
  "accessories": [],
  "allowedVehicles": [
    "bike",
    "ebike",
    "chair",
    "trail"
  ],
  "bounds": {
    "width": 1.04,
    "height": 1.8,
    "depth": 0.96
  },
  "triangleBudget": 2400,
  "model": {
    "version": 1,
    "parts": [
      {
        "id": "body",
        "primitive": "ellipsoid",
        "material": "shirt",
        "anchor": "body",
        "center": [-0.119, 1.22, 0],
        "size": [0.151, 0.272, 0.165],
        "roll": -0.39
      },
      {
        "id": "trouser_seat",
        "primitive": "bevel-box",
        "material": "pants",
        "anchor": "body",
        "center": [-0.218, 1.015, 0],
        "size": [0.235, 0.157, 0.263],
        "roll": -0.15
      },
      {
        "id": "right_collar",
        "primitive": "tube",
        "material": "shirt",
        "anchor": "neck",
        "from": [0.014, 1.427, 0.047],
        "to": [0.052, 1.389, 0.029],
        "radius": 0.009,
        "radius2": 0.005
      },
      {
        "id": "left_collar",
        "primitive": "tube",
        "material": "shirt",
        "anchor": "neck",
        "from": [0.014, 1.427, -0.047],
        "to": [0.052, 1.389, -0.029],
        "radius": 0.009,
        "radius2": 0.005
      },
      {
        "id": "neck",
        "primitive": "tube",
        "material": "skin",
        "anchor": "neck",
        "from": [-0.015, 1.405, 0],
        "to": [0.058, 1.545, 0],
        "radius": 0.042,
        "radius2": 0.038
      },
      {
        "id": "head",
        "primitive": "ellipsoid",
        "material": "skin",
        "anchor": "head",
        "center": [0.076, 1.608, 0],
        "size": [0.156, 0.180, 0.154],
        "roll": -0.03
      },
      {
        "id": "parted_hair",
        "primitive": "ellipsoid",
        "material": "hair",
        "anchor": "head",
        "center": [0.059, 1.665, 0],
        "size": [0.113, 0.084, 0.103],
        "roll": -0.11
      },
      {
        "id": "nose_bridge",
        "primitive": "tube",
        "material": "skin",
        "anchor": "head",
        "from": [0.185, 1.602, 0],
        "to": [0.202, 1.563, 0],
        "radius": 0.011,
        "radius2": 0.017
      },
      {
        "id": "mouth",
        "primitive": "tube",
        "material": "lips",
        "anchor": "head",
        "from": [0.184, 1.535, -0.018],
        "to": [0.184, 1.535, 0.018],
        "radius": 0.005,
        "radius2": 0.005
      },
      {
        "id": "left_eye",
        "primitive": "tube",
        "material": "hair",
        "anchor": "head",
        "from": [0.192, 1.599, -0.016],
        "to": [0.185, 1.6, -0.044],
        "radius": 0.0065,
        "radius2": 0.004
      },
      {
        "id": "left_brow",
        "primitive": "tube",
        "material": "hair",
        "anchor": "head",
        "from": [0.191, 1.61, -0.017],
        "to": [0.183, 1.613, -0.046],
        "radius": 0.0048,
        "radius2": 0.004
      },
      {
        "id": "left_ear",
        "primitive": "tube",
        "material": "skin",
        "anchor": "head",
        "from": [0.061, 1.601, -0.099],
        "to": [0.052, 1.567, -0.098],
        "radius": 0.016,
        "radius2": 0.013
      },
      {
        "id": "left_sleeve",
        "primitive": "tube",
        "material": "shirt",
        "anchor": "leftHand",
        "from": [-0.063, 1.378, -0.103],
        "to": [0.16, 1.218, -0.198],
        "radius": 0.052,
        "radius2": 0.042
      },
      {
        "id": "left_forearm",
        "primitive": "tube",
        "material": "skin",
        "anchor": "leftHand",
        "from": [0.148, 1.227, -0.196],
        "to": [0.401, 1.061, -0.23],
        "radius": 0.034,
        "radius2": 0.024
      },
      {
        "id": "left_hand",
        "primitive": "bevel-box",
        "material": "skin",
        "anchor": "leftHand",
        "center": [0.41, 1.054, -0.231],
        "size": [0.073, 0.045, 0.056],
        "roll": -0.13
      },
      {
        "id": "left_upper_leg",
        "primitive": "tube",
        "material": "skin",
        "anchor": "leftFoot",
        "from": [-0.225, 1.019, -0.091],
        "to": [0.047, 0.76, -0.133],
        "radius": 0.064,
        "radius2": 0.046
      },
      {
        "id": "left_knee",
        "primitive": "tube",
        "material": "skin",
        "anchor": "leftFoot",
        "from": [0.047, 0.76, -0.108],
        "to": [0.047, 0.76, -0.158],
        "radius": 0.044,
        "radius2": 0.043
      },
      {
        "id": "left_lower_leg",
        "primitive": "tube",
        "material": "socks",
        "anchor": "leftFoot",
        "from": [0.047, 0.76, -0.133],
        "to": [-0.09, 0.559, -0.142],
        "radius": 0.045,
        "radius2": 0.033
      },
      {
        "id": "left_ankle",
        "primitive": "tube",
        "material": "socks",
        "anchor": "leftFoot",
        "from": [-0.083, 0.578, -0.141],
        "to": [-0.093, 0.545, -0.143],
        "radius": 0.037,
        "radius2": 0.032
      },
      {
        "id": "left_shoe",
        "primitive": "bevel-box",
        "material": "shoe",
        "anchor": "leftFoot",
        "center": [-0.073, 0.519, -0.143],
        "size": [0.168, 0.066, 0.084],
        "roll": -0.046
      },
      {
        "id": "right_eye",
        "primitive": "tube",
        "material": "hair",
        "anchor": "head",
        "from": [0.192, 1.599, 0.016],
        "to": [0.185, 1.6, 0.044],
        "radius": 0.0065,
        "radius2": 0.004
      },
      {
        "id": "right_brow",
        "primitive": "tube",
        "material": "hair",
        "anchor": "head",
        "from": [0.191, 1.61, 0.017],
        "to": [0.183, 1.613, 0.046],
        "radius": 0.0048,
        "radius2": 0.004
      },
      {
        "id": "right_ear",
        "primitive": "tube",
        "material": "skin",
        "anchor": "head",
        "from": [0.061, 1.601, 0.099],
        "to": [0.052, 1.567, 0.098],
        "radius": 0.016,
        "radius2": 0.013
      },
      {
        "id": "right_sleeve",
        "primitive": "tube",
        "material": "shirt",
        "anchor": "rightHand",
        "from": [-0.063, 1.378, 0.103],
        "to": [0.16, 1.218, 0.198],
        "radius": 0.052,
        "radius2": 0.042
      },
      {
        "id": "right_forearm",
        "primitive": "tube",
        "material": "skin",
        "anchor": "rightHand",
        "from": [0.148, 1.227, 0.196],
        "to": [0.401, 1.061, 0.23],
        "radius": 0.034,
        "radius2": 0.024
      },
      {
        "id": "right_hand",
        "primitive": "bevel-box",
        "material": "skin",
        "anchor": "rightHand",
        "center": [0.41, 1.054, 0.231],
        "size": [0.073, 0.045, 0.056],
        "roll": -0.13
      },
      {
        "id": "right_upper_leg",
        "primitive": "tube",
        "material": "skin",
        "anchor": "rightFoot",
        "from": [-0.225, 1.019, 0.091],
        "to": [0.047, 0.76, 0.133],
        "radius": 0.064,
        "radius2": 0.046
      },
      {
        "id": "right_knee",
        "primitive": "tube",
        "material": "skin",
        "anchor": "rightFoot",
        "from": [0.047, 0.76, 0.108],
        "to": [0.047, 0.76, 0.158],
        "radius": 0.044,
        "radius2": 0.043
      },
      {
        "id": "right_lower_leg",
        "primitive": "tube",
        "material": "socks",
        "anchor": "rightFoot",
        "from": [0.047, 0.76, 0.133],
        "to": [-0.09, 0.559, 0.142],
        "radius": 0.045,
        "radius2": 0.033
      },
      {
        "id": "right_ankle",
        "primitive": "tube",
        "material": "socks",
        "anchor": "rightFoot",
        "from": [-0.083, 0.578, 0.141],
        "to": [-0.093, 0.545, 0.143],
        "radius": 0.037,
        "radius2": 0.032
      },
      {
        "id": "right_shoe",
        "primitive": "bevel-box",
        "material": "shoe",
        "anchor": "rightFoot",
        "center": [-0.073, 0.519, 0.143],
        "size": [0.168, 0.066, 0.084],
        "roll": -0.046
      }
    ]
  },
  "unlock": null
};
