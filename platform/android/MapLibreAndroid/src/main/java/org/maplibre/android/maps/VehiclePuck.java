package org.maplibre.android.maps;

import androidx.annotation.ColorInt;
import androidx.annotation.IntDef;
import androidx.annotation.NonNull;
import androidx.annotation.Nullable;

import java.lang.annotation.Retention;
import java.lang.annotation.RetentionPolicy;

/**
 * The navigation puck drawn as a 3D vehicle, set with {@link MapLibreMap#setVehiclePuck(VehiclePuck)}:
 * the model painted {@code color}, standing at its position facing {@code bearing}, with a soft
 * shadow, drawn over every layer. Set it again each frame the puck moves; the map reads the values
 * when it is set, so one instance may be reused.
 */
public final class VehiclePuck {

  public static final int MODEL_HATCHBACK = 0;
  public static final int MODEL_SUV = 1;
  public static final int MODEL_PICKUP = 2;
  public static final int MODEL_BIKE = 3;

  @IntDef({MODEL_HATCHBACK, MODEL_SUV, MODEL_PICKUP, MODEL_BIKE})
  @Retention(RetentionPolicy.SOURCE)
  public @interface Model {
  }

  @Model
  private int model;
  @ColorInt
  private int color;
  private double latitude;
  private double longitude;
  private double bearing;
  @Nullable
  private Double elevation;
  private double lift;

  /**
   * @param model     one of the {@code MODEL_} constants
   * @param color     the paint, in sRGB (the alpha is ignored)
   * @param latitude  where the puck stands
   * @param longitude where the puck stands
   * @param bearing   degrees clockwise from north
   */
  public VehiclePuck(@Model int model, @ColorInt int color, double latitude, double longitude, double bearing) {
    this.model = model;
    this.color = color;
    this.latitude = latitude;
    this.longitude = longitude;
    this.bearing = bearing;
  }

  /** Moves the puck: its position and facing, the values guidance changes every frame. */
  @NonNull
  public VehiclePuck withPose(double latitude, double longitude, double bearing) {
    this.latitude = latitude;
    this.longitude = longitude;
    this.bearing = bearing;
    return this;
  }

  @NonNull
  public VehiclePuck withModel(@Model int model, @ColorInt int color) {
    this.model = model;
    this.color = color;
    return this;
  }

  /**
   * Metres above sea level on the terrain's datum, or null, the default, to stand on the drawn
   * ground (the terrain at the position, or sea level without terrain) plus the lift.
   */
  @NonNull
  public VehiclePuck withElevation(@Nullable Double elevation) {
    this.elevation = elevation;
    return this;
  }

  /** Metres above the ground when no elevation is set: the route's height over a bridge deck. */
  @NonNull
  public VehiclePuck withLift(double lift) {
    this.lift = lift;
    return this;
  }

  @Model
  public int getModel() {
    return model;
  }

  @ColorInt
  public int getColor() {
    return color;
  }

  public double getLatitude() {
    return latitude;
  }

  public double getLongitude() {
    return longitude;
  }

  public double getBearing() {
    return bearing;
  }

  @Nullable
  public Double getElevation() {
    return elevation;
  }

  public double getLift() {
    return lift;
  }
}
