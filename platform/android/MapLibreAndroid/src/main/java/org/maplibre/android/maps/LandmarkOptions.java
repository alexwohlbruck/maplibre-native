package org.maplibre.android.maps;

import androidx.annotation.NonNull;
import androidx.annotation.Nullable;

import java.util.Arrays;

/**
 * How the map draws 3D landmarks, as the web app's landmark layer does: hand-made models placed
 * from Barrelman's {@code landmarks} tiles, each fetched when it comes into view and standing in for
 * the buildings it replaces. Hand it to {@link MapLibreMap#setLandmarks(LandmarkOptions)}.
 * <p>
 * The style must hide what a landmark replaces: its building and coaster-track layers read the
 * feature state {@code replaced} (the web's {@code hidingReplaced}), which the map sets.
 */
public final class LandmarkOptions {

  @NonNull
  private String sourceId = "landmarks";
  @NonNull
  private String sourceLayer = "landmarks";
  @Nullable
  private String modelUrl;
  @Nullable
  private String beforeLayerId;
  private boolean dark;
  private float opacity = 1;
  private boolean reducedMotion;
  @NonNull
  private String[] indoorBuildings = new String[0];
  @Nullable
  private float[] surfaces;

  /** The placements' source; the default is {@code landmarks}. */
  @NonNull
  public LandmarkOptions withSourceId(@NonNull String sourceId) {
    this.sourceId = sourceId;
    return this;
  }

  /** The placements' source-layer; the default is {@code landmarks}. */
  @NonNull
  public LandmarkOptions withSourceLayer(@NonNull String sourceLayer) {
    this.sourceLayer = sourceLayer;
    return this;
  }

  /**
   * Where a model is fetched from, {@code {file}} standing for its file name; null (the default)
   * fetches it beside the source's tiles, as Barrelman serves them.
   */
  @NonNull
  public LandmarkOptions withModelUrl(@Nullable String modelUrl) {
    this.modelUrl = modelUrl;
    return this;
  }

  /** The layer the landmarks are drawn under; null: the style's object anchor, or the first symbol layer. */
  @NonNull
  public LandmarkOptions withBeforeLayerId(@Nullable String beforeLayerId) {
    this.beforeLayerId = beforeLayerId;
    return this;
  }

  /** The night map's colours and lights. */
  @NonNull
  public LandmarkOptions withDark(boolean dark) {
    this.dark = dark;
    return this;
  }

  /** Below 1 the landmarks draw see-through. */
  @NonNull
  public LandmarkOptions withOpacity(float opacity) {
    this.opacity = opacity;
    return this;
  }

  /** Hold moving parts (a Ferris wheel) still, as with the system's remove-animations setting. */
  @NonNull
  public LandmarkOptions withReducedMotion(boolean reducedMotion) {
    this.reducedMotion = reducedMotion;
    return this;
  }

  /** OSM refs ({@code way/123}) of buildings a floor plan shows the inside of. */
  @NonNull
  public LandmarkOptions withIndoorBuildings(@NonNull String[] indoorBuildings) {
    this.indoorBuildings = indoorBuildings.clone();
    return this;
  }

  /**
   * The map's colours for lawns, walkways and planting, sRGB 0-1: foliage, foliage alt, bark, grass,
   * path and path casing, three floats each; null (the default) uses the flavor's.
   */
  @NonNull
  public LandmarkOptions withSurfaces(@Nullable float[] surfaces) {
    if (surfaces != null && surfaces.length != 18) {
      throw new IllegalArgumentException("surfaces take 18 floats");
    }
    this.surfaces = surfaces == null ? null : surfaces.clone();
    return this;
  }

  @NonNull
  public String getSourceId() {
    return sourceId;
  }

  @NonNull
  public String getSourceLayer() {
    return sourceLayer;
  }

  @Nullable
  public String getModelUrl() {
    return modelUrl;
  }

  @Nullable
  public String getBeforeLayerId() {
    return beforeLayerId;
  }

  public boolean isDark() {
    return dark;
  }

  public float getOpacity() {
    return opacity;
  }

  public boolean isReducedMotion() {
    return reducedMotion;
  }

  @NonNull
  public String[] getIndoorBuildings() {
    return indoorBuildings.clone();
  }

  @Nullable
  public float[] getSurfaces() {
    return surfaces == null ? null : surfaces.clone();
  }

  @Override
  public boolean equals(Object o) {
    if (this == o) {
      return true;
    }
    if (!(o instanceof LandmarkOptions)) {
      return false;
    }
    LandmarkOptions that = (LandmarkOptions) o;
    return dark == that.dark && Float.compare(opacity, that.opacity) == 0 && reducedMotion == that.reducedMotion
      && sourceId.equals(that.sourceId) && sourceLayer.equals(that.sourceLayer)
      && (modelUrl == null ? that.modelUrl == null : modelUrl.equals(that.modelUrl))
      && (beforeLayerId == null ? that.beforeLayerId == null : beforeLayerId.equals(that.beforeLayerId))
      && Arrays.equals(indoorBuildings, that.indoorBuildings) && Arrays.equals(surfaces, that.surfaces);
  }

  @Override
  public int hashCode() {
    return sourceId.hashCode() * 31 + (dark ? 1 : 0);
  }
}
