package org.maplibre.android.maps;

import androidx.annotation.NonNull;

/**
 * Clip distances for the map's camera, for {@link MapLibreMap#setNearFarZ(NearFarZ)}.
 * <p>
 * Both are distances from the camera in the map's own pixels at its centre: the units of the
 * camera's distance to the centre of the view, {@code 0.5 * height / tan(fieldOfView / 2)} with
 * {@code height} the map view's height in pixels divided by its pixel ratio.
 */
public final class NearFarZ {

  /** The distance to the near clip plane. */
  public final double nearZ;

  /** The distance to the far clip plane. */
  public final double farZ;

  public NearFarZ(double nearZ, double farZ) {
    this.nearZ = nearZ;
    this.farZ = farZ;
  }

  @Override
  public boolean equals(Object o) {
    if (this == o) {
      return true;
    }
    if (!(o instanceof NearFarZ)) {
      return false;
    }
    NearFarZ other = (NearFarZ) o;
    return Double.compare(nearZ, other.nearZ) == 0 && Double.compare(farZ, other.farZ) == 0;
  }

  @Override
  public int hashCode() {
    return 31 * Double.hashCode(nearZ) + Double.hashCode(farZ);
  }

  @NonNull
  @Override
  public String toString() {
    return "NearFarZ{nearZ=" + nearZ + ", farZ=" + farZ + "}";
  }
}
