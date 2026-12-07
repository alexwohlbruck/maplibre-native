// Parchment fork additions to the style spec, mirroring the web fork's `src/style-spec/fork_extensions.ts`
// (alexwohlbruck/maplibre-gl-js). Every entry keeps the web fork's name, type, default, expression and transition.

/** @param {any} spec */
export function addParchmentProperties(spec) {
  const layoutLine = spec.layout_line;
  const paintLine = spec.paint_line;
  const layoutSymbol = spec.layout_symbol;
  const layoutFillExtrusion = spec["layout_fill-extrusion"];
  const paintFillExtrusion = spec["paint_fill-extrusion"];

  // The terrain object has no generated code: src/mln/style/conversion/terrain.cpp reads it by hand.
  spec.terrain["shading"] ||= {
    "type": "number",
    "default": 0,
    "minimum": 0,
    "maximum": 4,
    "doc": "How strongly the style's light shades the terrain's slopes: 0 leaves it unshaded, 1 shades it as the light lights fill extrusions, and more exaggerates the relief."
  };

  layoutLine["line-rounded-corner-distance"] ||= {
    "type": "number",
    "default": 0,
    "minimum": 0,
    "units": "meters",
    "doc": "Rounds the corners of polygon outlines by this distance, matching `fill-extrusion-rounded-corner-distance`. Has no effect on line geometry.",
    "expression": { "interpolated": false, "parameters": [] },
    "property-type": "data-constant"
  };

  layoutLine["line-elevation-profile"] ||= {
    "type": "string",
    "default": "",
    "doc": "Heights along the line, as runs separated by `;` of comma-separated integer triples (longitude and latitude in 1e-7 degrees, height in decimetres; later points are deltas). A run prefixed with `~` is measured from the terrain. A layer with a profile is drawn in 3D while terrain is enabled.",
    "expression": { "interpolated": false, "parameters": ["zoom", "feature"] },
    "property-type": "data-driven"
  };

  paintLine["line-pitch-alignment"] ||= {
    "type": "enum",
    "values": {
      "map": { "doc": "The line lies in the plane of the map, so it narrows as the map tilts away." },
      "viewport": { "doc": "The line keeps its width and offset in pixels however the map is tilted." }
    },
    "default": "map",
    "doc": "How a line drawn with `line-elevation-profile` is widened under a tilted camera.",
    "requires": ["line-elevation-profile"],
    "expression": { "interpolated": false, "parameters": ["zoom"] },
    "property-type": "data-constant"
  };

  // Mapbox GL's property of the same name and semantics.
  paintLine["line-occlusion-opacity"] ||= {
    "type": "number",
    "default": 0,
    "minimum": 0,
    "maximum": 1,
    "transition": true,
    "doc": "Opacity multiplier (multiplies `line-opacity`) of the parts of the line hidden behind 3D features nearer the camera: fill extrusions, 3D custom layers and the terrain. 0 hides them, 1 draws them as the rest of the line.",
    "expression": { "interpolated": true, "parameters": ["zoom"] },
    "property-type": "data-constant"
  };

  paintLine["line-depth-occlusion-factor"] ||= {
    "type": "number",
    "default": 1,
    "minimum": 0,
    "maximum": 1,
    "doc": "Whether a line drawn with `line-elevation-profile` is hidden behind 3D features nearer the camera: 0 draws it over them, any larger value hides it.",
    "requires": ["line-elevation-profile"],
    "expression": { "interpolated": false, "parameters": ["zoom"] },
    "property-type": "data-constant"
  };

  // Upstream GL JS (style-spec 26.x) property that Native's reference spec does not have yet.
  layoutSymbol["symbol-height-offset"] ||= {
    "type": "number",
    "default": 0,
    "units": "meters",
    "doc": "The height above the anchor, in meters, at which the symbol is placed. Use `symbol-height-anchor` to control what this height is measured from.",
    "requires": [{ "symbol-placement": ["point"] }],
    "expression": { "interpolated": true, "parameters": ["zoom", "feature"] },
    "property-type": "data-driven"
  };

  // Upstream's definition, made data-driven as the web fork does.
  layoutSymbol["symbol-height-anchor"] ||= {
    "type": "enum",
    "values": {
      "ground": { "doc": "`symbol-height-offset` is measured from the ground below the symbol, or zero without terrain." },
      "absolute": { "doc": "`symbol-height-offset` is measured from sea level, ignoring the terrain under the symbol." }
    },
    "default": "ground",
    "doc": "Defines what `symbol-height-offset` is measured from.",
    "requires": ["symbol-height-offset"],
    "expression": { "interpolated": false, "parameters": ["zoom", "feature"] },
    "property-type": "data-driven"
  };

  layoutSymbol["symbol-elevation-profile"] ||= {
    "type": "string",
    "default": "",
    "doc": "Heights along the feature, in the format of `line-elevation-profile`. A symbol placed within reach of a run takes the run's height under its anchor in place of `symbol-height-offset` and `symbol-height-anchor`.",
    "expression": { "interpolated": false, "parameters": ["zoom", "feature"] },
    "property-type": "data-driven"
  };

  layoutSymbol["symbol-anchor-offset"] ||= {
    "type": "array",
    "value": "number",
    "length": 2,
    "default": [0, 0],
    "units": "pixels",
    "doc": "Offset distance of the symbol anchor from its geometry, in pixels. The offset shifts icon and text together and is not affected by `icon-rotate` or scaled by `icon-size`. Interpretation of the vector depends on `symbol-anchor-offset-alignment`.",
    "expression": { "interpolated": true, "parameters": ["zoom", "feature"] },
    "property-type": "data-driven"
  };

  layoutSymbol["symbol-anchor-offset-alignment"] ||= {
    "type": "enum",
    "values": {
      "map": { "doc": "The offset vector is aligned to the map: positive x points east, positive y points south." },
      "viewport": { "doc": "The offset vector is aligned to the viewport: positive x points right, positive y points down." }
    },
    "default": "viewport",
    "doc": "Controls the frame of reference of `symbol-anchor-offset`.",
    "requires": ["symbol-anchor-offset"],
    "expression": { "interpolated": false, "parameters": ["zoom"] },
    "property-type": "data-constant"
  };

  layoutFillExtrusion["fill-extrusion-ground"] ||= {
    "type": "enum",
    "values": {
      "footprint": { "doc": "Each extrusion stands on the lowest ground under its footprint, and its top clears the highest." },
      "center": { "doc": "Each extrusion stands on the ground at one point in the middle of its footprint, which every tile holding a piece of it agrees on." }
    },
    "default": "footprint",
    "doc": "Where under 3D terrain an extrusion reads the ground it stands on. Has no effect without terrain.",
    "expression": { "interpolated": false, "parameters": ["zoom"] },
    "property-type": "data-constant"
  };

  paintFillExtrusion["fill-extrusion-cast-shadows"] ||= {
    "type": "boolean",
    "default": false,
    "doc": "Whether the layer takes part in the map's shading: its extrusions cast shadows and ground occlusion, and are shaded by them. Has no effect until shading is enabled on the map.",
    "expression": { "interpolated": false, "parameters": ["zoom"] },
    "property-type": "data-constant"
  };

  paintFillExtrusion["fill-extrusion-roof-color"] ||= {
    "type": "color",
    "default": "rgba(0, 0, 0, 0)",
    "transition": true,
    "requires": ["fill-extrusion-cast-shadows"],
    "doc": "The color of an extrusion's top face under the map's shading. A fully transparent color, the default, leaves the top the color of the walls.",
    "expression": { "interpolated": true, "parameters": ["zoom", "feature", "feature-state"] },
    "property-type": "data-driven"
  };

  for (const [name, doc] of [
    ["fill-extrusion-facade-style", "A number handed to the shading's wall shader for each extrusion, to choose how its walls are drawn."],
    ["fill-extrusion-facade-seed", "A whole number from 0 to 65535 handed to the shading's wall shader for each extrusion, hashed to vary one building from the next."],
  ]) {
    paintFillExtrusion[name] ||= {
      "type": "number",
      "default": 0,
      "requires": ["fill-extrusion-cast-shadows"],
      doc,
      "expression": { "interpolated": false, "parameters": ["zoom", "feature", "feature-state"] },
      "property-type": "data-driven"
    };
  }
}
