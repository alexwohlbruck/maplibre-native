package org.maplibre.android.maps;

import androidx.annotation.NonNull;
import androidx.annotation.Nullable;

/**
 * How the map draws 3D objects, as the web app's object layer does: street furniture, street trees
 * and tree rows, woods, shrubs, flower beds, solar arrays, fences, walls, hedges, guard rails,
 * catenary, power lines, sport props, golf flags and road fixtures. Hand it to
 * {@link MapLibreMap#setObjects(ObjectOptions)}.
 */
public final class ObjectOptions {

  @NonNull
  private final byte[] models;
  @NonNull
  private String detailSourceId = "detail";
  @NonNull
  private String furnitureSourceId = "furniture";
  @NonNull
  private String basemapSourceId = "openmaptiles";
  @Nullable
  private String beforeLayerId;
  private boolean dark;
  private boolean seasons;
  private double year = 182.0 / 365;
  private float opacity = 1;
  private boolean reducedMotion;

  /**
   * @param models the app's bundled model pack (the web's {@code public/models/objects.<hash>.pack})
   */
  public ObjectOptions(@NonNull byte[] models) {
    this.models = models;
  }

  /** Barrelman's detail source; the default is {@code detail}. */
  @NonNull
  public ObjectOptions withDetailSourceId(@NonNull String detailSourceId) {
    this.detailSourceId = detailSourceId;
    return this;
  }

  /** Barrelman's street furniture source; the default is {@code furniture}. */
  @NonNull
  public ObjectOptions withFurnitureSourceId(@NonNull String furnitureSourceId) {
    this.furnitureSourceId = furnitureSourceId;
    return this;
  }

  /** The basemap, whose woods are planted; the default is {@code openmaptiles}. */
  @NonNull
  public ObjectOptions withBasemapSourceId(@NonNull String basemapSourceId) {
    this.basemapSourceId = basemapSourceId;
    return this;
  }

  /** The layer the objects are drawn under; null for the style's object anchor or first symbol layer. */
  @NonNull
  public ObjectOptions withBeforeLayerId(@Nullable String beforeLayerId) {
    this.beforeLayerId = beforeLayerId;
    return this;
  }

  /** The night map's colours. */
  @NonNull
  public ObjectOptions withDark(boolean dark) {
    this.dark = dark;
    return this;
  }

  /**
   * Whether the plants follow the year, and where it stands, 0-1 from January 1st in the north (the
   * web's {@code yearAt}); off, each holds its summer look.
   */
  @NonNull
  public ObjectOptions withSeasons(boolean seasons, double year) {
    this.seasons = seasons;
    this.year = year;
    return this;
  }

  /** Below 1 the objects draw see-through. */
  @NonNull
  public ObjectOptions withOpacity(float opacity) {
    this.opacity = opacity;
    return this;
  }

  /** Plants appear whole instead of growing in, as with the system's remove-animations setting. */
  @NonNull
  public ObjectOptions withReducedMotion(boolean reducedMotion) {
    this.reducedMotion = reducedMotion;
    return this;
  }

  @NonNull
  public byte[] getModels() {
    return models;
  }

  @NonNull
  public String getDetailSourceId() {
    return detailSourceId;
  }

  @NonNull
  public String getFurnitureSourceId() {
    return furnitureSourceId;
  }

  @NonNull
  public String getBasemapSourceId() {
    return basemapSourceId;
  }

  @Nullable
  public String getBeforeLayerId() {
    return beforeLayerId;
  }

  public boolean isDark() {
    return dark;
  }

  public boolean isSeasons() {
    return seasons;
  }

  public double getYear() {
    return year;
  }

  public float getOpacity() {
    return opacity;
  }

  public boolean isReducedMotion() {
    return reducedMotion;
  }
}
