package org.maplibre.android.maps;

import androidx.annotation.NonNull;
import androidx.annotation.Nullable;

import java.util.Arrays;

/**
 * How the map shades the fill-extrusion layers marked {@code fill-extrusion-cast-shadows}, set with
 * {@link MapLibreMap#setShading(ShadingOptions)}: sun shadows on each other and the ground, ground
 * occlusion round their footprints, darkened wall feet, and at night the light lit buildings spill.
 * The web fork's {@code ShadingOptions}, with its defaults. The walls are lit by the style's light,
 * so set it to match the sun.
 */
public final class ShadingOptions {

  /** The master switch. */
  public boolean enabled = true;
  /** Nothing is shaded below this zoom; the occlusion's radius runs from it to {@link #maxZoom}. */
  public double minZoom = 14;
  public double maxZoom = 20;
  /** How dark a wall's foot is, and the share of the wall the darkening reaches up. */
  public float strength = 0.5f;
  public float band = 1f;
  /** The roofline edge's darkness, and its width in device pixels. */
  public float edge = 0f;
  public float edgeWidth = 1.5f;
  /** The walls' facades, or null for plain walls. */
  @Nullable
  public FacadeOptions facades;
  public boolean sunShadows = true;
  public boolean groundOcclusion = true;
  /** How much of the shadows and occlusion shows, 0 to 1. */
  public float visibility = 1f;
  /**
   * Pitches in degrees over which the visibility eases in; equal values (the default) leave it the
   * same at every pitch. The web app's "when tilted" shadows use 2 and 8.
   */
  public double visibilityPitchFrom = 0;
  public double visibilityPitchTo = 0;
  /** Below 1 the ground effects thin with the extrusions over them. */
  public float opacity = 1f;
  /** The tallest caster, metres. */
  public float sunCeiling = 400f;
  /** A shadow's length as a multiple of its caster's height. */
  public float heightScale = 0.38f;
  /** A shadow's darkness on the ground. */
  public float shadowAlpha = 0.35f;
  /** The ground-plane direction a shadow falls: east, north. */
  @NonNull
  public float[] shadowOffset = {-0.5f, 0.5f};
  /** The shadows' tint on the ground, linear rgb. */
  @NonNull
  public float[] shadowColor = {0f, 0f, 0f};
  /** Wall tints facing the light and turned from it; components may pass 1. */
  @NonNull
  public float[] sunTint = {1f, 1f, 1f};
  @NonNull
  public float[] skyTint = {1f, 1f, 1f};
  /** How much lighter a wall is at its top than its foot, and a roof than the walls. */
  public float wallRise = 0f;
  public float roofLift = 0f;
  /** Zoom levels past {@link #minZoom} the ground effects ramp in over. */
  public float fadeZoom = 1.2f;
  /** The occlusion looking straight down, as a share, reaching all of it by topDownPitch degrees. */
  public float topDownOpacity = 0.5f;
  public float topDownPitch = 25f;
  /** The occlusion's radius in device pixels at the minimum and maximum zoom, and its strength. */
  public float aoRadiusMin = 30f;
  public float aoRadiusMax = 120f;
  public float aoIntensity = 0.8f;
  /** Texels on a side of the sun's depth map. */
  public int shadowMapSize = 2048;
  /** How much of the lamplight shows: 0 for none, a night's lever. */
  public float lightIntensity = 0f;
  /** The colour lit buildings spill, the metres it is softened over, the metres up a wall it fades. */
  @NonNull
  public float[] spillColor = {1f, 0.8f, 0.55f};
  public float lightBlur = 3f;
  public float lightHeight = 6f;

  /** The fields in the order the native side reads them (native_map_view.cpp, shadingFrom). */
  @NonNull
  float[] toArray() {
    FacadeOptions f = facades;
    return new float[] {
      enabled ? 1 : 0, (float) minZoom, (float) maxZoom, strength, band, edge, edgeWidth,
      sunShadows ? 1 : 0, groundOcclusion ? 1 : 0, visibility, (float) visibilityPitchFrom, (float) visibilityPitchTo,
      opacity, sunCeiling, heightScale, shadowAlpha, shadowOffset[0], shadowOffset[1],
      shadowColor[0], shadowColor[1], shadowColor[2], sunTint[0], sunTint[1], sunTint[2],
      skyTint[0], skyTint[1], skyTint[2], wallRise, roofLift, fadeZoom, topDownOpacity, topDownPitch,
      aoRadiusMin, aoRadiusMax, aoIntensity, shadowMapSize, lightIntensity,
      spillColor[0], spillColor[1], spillColor[2], lightBlur, lightHeight,
      f != null ? 1 : 0,
      f != null ? f.glass[0] : 0, f != null ? f.glass[1] : 0, f != null ? f.glass[2] : 0,
      f != null ? f.glassMix : 0, f != null ? f.night : 0,
      f != null ? f.windowLight[0] : 0, f != null ? f.windowLight[1] : 0, f != null ? f.windowLight[2] : 0,
      f != null ? f.windowGlow : 0, f != null ? f.litScale : 0,
    };
  }

  @Override
  public boolean equals(Object o) {
    if (this == o) {
      return true;
    }
    if (!(o instanceof ShadingOptions)) {
      return false;
    }
    ShadingOptions other = (ShadingOptions) o;
    return Arrays.equals(toArray(), other.toArray());
  }

  @Override
  public int hashCode() {
    return Arrays.hashCode(toArray());
  }
}
