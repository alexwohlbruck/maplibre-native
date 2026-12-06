package org.maplibre.android.maps;

import androidx.annotation.IntDef;
import androidx.annotation.Nullable;

import java.lang.annotation.Retention;
import java.lang.annotation.RetentionPolicy;
import java.util.Objects;

/**
 * What the globe sky draws around and over the planet, set with
 * {@link MapLibreMap#setGlobeSky(GlobeSkyOptions)}: space, the sun, stars and the Milky Way, the
 * atmosphere's halo and daylight haze, and, with lighting, the night side with its city lights. It
 * draws over every layer while the map is a globe below zoom level 6, fading out from zoom level 4.
 */
public final class GlobeSkyOptions {

  /** {@code night-lights.webp}: single channel, longitude -180 at the left. */
  public static final int IMAGE_NIGHT_LIGHTS = 0;
  /** {@code milky-way.webp}: galactic coordinates, the Galactic Centre in the middle. */
  public static final int IMAGE_MILKY_WAY = 1;
  /** {@code transmittance.png}: the 256 x 64 sunlight transmission lookup. */
  public static final int IMAGE_TRANSMITTANCE = 2;
  /** {@code clouds.webp}: single channel. */
  public static final int IMAGE_CLOUDS = 3;
  /** {@code ocean-mask.webp}: single channel, white is ocean. */
  public static final int IMAGE_OCEAN_MASK = 4;
  /** {@code moon.webp}: the near side centred. */
  public static final int IMAGE_MOON = 5;

  /** The images the globe sky samples, the web's {@code assets/map-globe} files. */
  @IntDef({IMAGE_NIGHT_LIGHTS, IMAGE_MILKY_WAY, IMAGE_TRANSMITTANCE, IMAGE_CLOUDS, IMAGE_OCEAN_MASK, IMAGE_MOON})
  @Retention(RetentionPolicy.SOURCE)
  public @interface Image {
  }

  private final boolean satellite;
  private final boolean hidden;
  private final boolean lighting;
  private final boolean clouds;
  @Nullable
  private final Long timeMillis;

  /**
   * @param satellite  the satellite or hybrid basemap: darker nights, the moon, ocean glint and the cloud cover
   * @param hidden     leaves the space around the globe to whatever is behind the map
   * @param lighting   lights the planet by the sun; on while the Day & Night layer is on
   * @param clouds     draws the cloud cover on a basemap other than satellite
   * @param timeMillis the instant the sun, moon and stars are placed for, in milliseconds since the epoch;
   *                   null is now, read each time the map redraws
   */
  public GlobeSkyOptions(boolean satellite, boolean hidden, boolean lighting, boolean clouds,
                         @Nullable Long timeMillis) {
    this.satellite = satellite;
    this.hidden = hidden;
    this.lighting = lighting;
    this.clouds = clouds;
    this.timeMillis = timeMillis;
  }

  public boolean isSatellite() {
    return satellite;
  }

  public boolean isHidden() {
    return hidden;
  }

  public boolean isLighting() {
    return lighting;
  }

  public boolean isClouds() {
    return clouds;
  }

  @Nullable
  public Long getTimeMillis() {
    return timeMillis;
  }

  @Override
  public boolean equals(Object o) {
    if (this == o) {
      return true;
    }
    if (!(o instanceof GlobeSkyOptions)) {
      return false;
    }
    GlobeSkyOptions other = (GlobeSkyOptions) o;
    return satellite == other.satellite && hidden == other.hidden && lighting == other.lighting
      && clouds == other.clouds && Objects.equals(timeMillis, other.timeMillis);
  }

  @Override
  public int hashCode() {
    return Objects.hash(satellite, hidden, lighting, clouds, timeMillis);
  }
}
