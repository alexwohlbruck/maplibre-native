package org.maplibre.android.maps;

import androidx.annotation.NonNull;
import androidx.annotation.Nullable;

import org.maplibre.android.geometry.LatLng;

import java.util.ArrayList;
import java.util.List;

/**
 * A route laid over the 3D bridge decks it rides, set with
 * {@link MapLibreMap#setDeckRoute(String, DeckRoute)}. Pass the line as drawn, and for a route with
 * a measure (guidance) its metres along the route at each point, so the travelled part is drawn apart
 * and the stretches laid are reported.
 */
public final class DeckRoute {

  @NonNull
  private final List<LatLng> line;
  @Nullable
  private double[] distances;
  private double offset;
  @Nullable
  private double[] ridingSpans;

  public DeckRoute(@NonNull List<LatLng> line) {
    this.line = new ArrayList<>(line);
  }

  @NonNull
  public List<LatLng> getLine() {
    return line;
  }

  /**
   * @param distances metres along the route at each point of the line, or null for a route without a
   *                  measure
   */
  @NonNull
  public DeckRoute withDistances(@Nullable double[] distances) {
    this.distances = distances == null ? null : distances.clone();
    return this;
  }

  @Nullable
  public double[] getDistances() {
    return distances;
  }

  /**
   * @param offset metres right of its line the route is drawn
   */
  @NonNull
  public DeckRoute withOffset(double offset) {
    this.offset = offset;
    return this;
  }

  public double getOffset() {
    return offset;
  }

  /**
   * @param spans the stretches of a measured route that may ride a deck, as start and end metres in
   *              turn; null or empty: anywhere a deck runs its way
   */
  @NonNull
  public DeckRoute withRidingSpans(@Nullable double[] spans) {
    this.ridingSpans = spans == null ? null : spans.clone();
    return this;
  }

  @Nullable
  public double[] getRidingSpans() {
    return ridingSpans;
  }

  double[] coordinates() {
    double[] out = new double[line.size() * 2];
    for (int i = 0; i < line.size(); i++) {
      out[i * 2] = line.get(i).getLatitude();
      out[i * 2 + 1] = line.get(i).getLongitude();
    }
    return out;
  }
}
