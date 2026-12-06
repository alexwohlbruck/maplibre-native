package org.maplibre.android.maps;

import android.graphics.Color;

import androidx.annotation.ColorInt;
import androidx.annotation.NonNull;
import androidx.annotation.Nullable;

import java.util.Arrays;
import java.util.Collections;
import java.util.HashMap;
import java.util.List;
import java.util.Map;
import java.util.Objects;

/**
 * How the map draws bridges as the 3D decks Barrelman bakes into a detail source's tiles, requested
 * with {@code decks=1}. Pass to {@link MapLibreMap#setDecks(DeckOptions)}. The decks draw only while
 * the style has terrain; while they stand in for the flat bridge layers, the map mutes those.
 */
public final class DeckOptions {

  /** The deck materials a palette may colour, in the order the engine reads them. */
  public static final List<String> MATERIALS = Collections.unmodifiableList(Arrays.asList(
    "surface", "concrete", "parapet", "track", "deck", "lowRoad", "lowMajor", "lowHighway", "lowPath",
    "walkway", "rail", "white", "yellow", "green", "red", "route", "routeCasing", "travelled",
    "travelledCasing"));

  @NonNull
  private final String detailSourceId;
  @NonNull
  private String deckSourceLayer = "bridge_decks";
  @Nullable
  private String beforeLayerId;
  private boolean drawn = true;
  private float opacity = 1;
  private boolean hdRoads = true;
  @Nullable
  private Map<String, Integer> palette;

  /**
   * @param detailSourceId the vector source whose tiles carry the deck pieces
   */
  public DeckOptions(@NonNull String detailSourceId) {
    this.detailSourceId = detailSourceId;
  }

  /** The source layer listing the decks; {@code bridge_decks} by default. */
  @NonNull
  public DeckOptions withDeckSourceLayer(@NonNull String deckSourceLayer) {
    this.deckSourceLayer = deckSourceLayer;
    return this;
  }

  /**
   * The layer the decks are drawn under. Null or missing: the layer the style's {@code parchment:object-anchor}
   * metadata names, or the first symbol layer without it.
   */
  @NonNull
  public DeckOptions withBeforeLayerId(@Nullable String beforeLayerId) {
    this.beforeLayerId = beforeLayerId;
    return this;
  }

  /** When false, the decks still mute the flat bridges they cover but draw nothing. */
  @NonNull
  public DeckOptions withDrawn(boolean drawn) {
    this.drawn = drawn;
    return this;
  }

  /** Below 1 the decks draw see-through. */
  @NonNull
  public DeckOptions withOpacity(float opacity) {
    this.opacity = opacity;
    return this;
  }

  /** Whether the map draws lane-level roads, which the decks' street-zoom paint matches. */
  @NonNull
  public DeckOptions withHdRoads(boolean hdRoads) {
    this.hdRoads = hdRoads;
    return this;
  }

  /**
   * Deck colours by material name (see {@link #MATERIALS}), each replacing the style's
   * {@code parchment:deck-palette} colour; null uses the style's.
   */
  @NonNull
  public DeckOptions withPalette(@Nullable Map<String, Integer> palette) {
    this.palette = palette == null ? null : new HashMap<>(palette);
    return this;
  }

  @NonNull
  public String getDetailSourceId() {
    return detailSourceId;
  }

  @NonNull
  public String getDeckSourceLayer() {
    return deckSourceLayer;
  }

  @Nullable
  public String getBeforeLayerId() {
    return beforeLayerId;
  }

  public boolean isDrawn() {
    return drawn;
  }

  public float getOpacity() {
    return opacity;
  }

  public boolean isHdRoads() {
    return hdRoads;
  }

  @Nullable
  public Map<String, Integer> getPalette() {
    return palette == null ? null : Collections.unmodifiableMap(palette);
  }

  /** The palette as rgb from 0 to 1 per material, NaN where the style's colour stays; null without one. */
  @Nullable
  float[] paletteComponents() {
    if (palette == null) {
      return null;
    }
    float[] components = new float[MATERIALS.size() * 3];
    Arrays.fill(components, Float.NaN);
    for (int i = 0; i < MATERIALS.size(); i++) {
      Integer color = palette.get(MATERIALS.get(i));
      if (color == null) {
        continue;
      }
      @ColorInt int c = color;
      components[i * 3] = Color.red(c) / 255f;
      components[i * 3 + 1] = Color.green(c) / 255f;
      components[i * 3 + 2] = Color.blue(c) / 255f;
    }
    return components;
  }

  @Override
  public boolean equals(Object o) {
    if (this == o) {
      return true;
    }
    if (!(o instanceof DeckOptions)) {
      return false;
    }
    DeckOptions other = (DeckOptions) o;
    return drawn == other.drawn && Float.compare(opacity, other.opacity) == 0 && hdRoads == other.hdRoads
      && detailSourceId.equals(other.detailSourceId) && deckSourceLayer.equals(other.deckSourceLayer)
      && Objects.equals(beforeLayerId, other.beforeLayerId) && Objects.equals(palette, other.palette);
  }

  @Override
  public int hashCode() {
    return Objects.hash(detailSourceId, deckSourceLayer, beforeLayerId, drawn, opacity, hdRoads, palette);
  }
}
