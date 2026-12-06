#import <MapLibre.h>
#import <XCTest/XCTest.h>

@interface MLNMapViewHidingTests : XCTestCase <MLNMapViewDelegate>

@property (nonatomic) MLNMapView *mapView;
@property (nonatomic) XCTestExpectation *styleLoadingExpectation;

@end

@implementation MLNMapViewHidingTests

- (void)setUp {
    [super setUp];

    NSURL *styleURL = [[NSBundle bundleForClass:[self class]] URLForResource:@"one-liner" withExtension:@"json"];
    self.mapView = [[MLNMapView alloc] initWithFrame:CGRectMake(0, 0, 400, 400) styleURL:styleURL];
    self.mapView.delegate = self;

    if (!self.mapView.style) {
        _styleLoadingExpectation = [self expectationWithDescription:@"Map view should finish loading style."];
        [self waitForExpectationsWithTimeout:10 handler:nil];
    }
}

- (void)mapView:(MLNMapView *)mapView didFinishLoadingStyle:(MLNStyle *)style {
    [_styleLoadingExpectation fulfill];
}

- (void)tearDown {
    self.mapView = nil;
    [super tearDown];
}

- (MLNSymbolStyleLayer *)addLabels {
    MLNShapeSource *source = [[MLNShapeSource alloc] initWithIdentifier:@"points" shape:nil options:nil];
    [self.mapView.style addSource:source];
    MLNSymbolStyleLayer *layer = [[MLNSymbolStyleLayer alloc] initWithIdentifier:@"labels" source:source];
    [self.mapView.style addLayer:layer];
    return layer;
}

- (void)testMutingALayerKeepsItInTheStyle {
    MLNSymbolStyleLayer *layer = [self addLabels];
    XCTAssertFalse([self.mapView.style isLayerMutedWithIdentifier:@"labels"]);

    [self.mapView.style setLayerMuted:YES forLayerWithIdentifier:@"labels"];
    XCTAssertTrue([self.mapView.style isLayerMutedWithIdentifier:@"labels"]);
    XCTAssertTrue(layer.visible);
    XCTAssertNotNil([self.mapView.style layerWithIdentifier:@"labels"]);

    [self.mapView.style setLayerMuted:NO forLayerWithIdentifier:@"labels"];
    XCTAssertFalse([self.mapView.style isLayerMutedWithIdentifier:@"labels"]);
}

- (void)testMutingAMissingLayerDoesNothing {
    [self.mapView.style setLayerMuted:YES forLayerWithIdentifier:@"missing"];
    XCTAssertFalse([self.mapView.style isLayerMutedWithIdentifier:@"missing"]);
}

- (void)testSymbolClipTakesAPolygonOrNil {
    [self addLabels];
    CLLocationCoordinate2D corners[] = {{-1, -1}, {-1, 1}, {1, 1}, {1, -1}, {-1, -1}};
    MLNPolygon *area = [MLNPolygon polygonWithCoordinates:corners count:5];
    [self.mapView setSymbolClipArea:area forLayerIdentifiers:@[@"labels"]];
    [self.mapView setSymbolClipArea:[MLNMultiPolygon multiPolygonWithPolygons:@[area]] forLayerIdentifiers:@[@"labels"]];
    [self.mapView setSymbolClipArea:nil forLayerIdentifiers:@[@"labels"]];
}

- (void)testIsolatedCollisionLayerIdentifiers {
    XCTAssertEqualObjects(self.mapView.isolatedCollisionLayerIdentifiers, @[]);

    self.mapView.isolatedCollisionLayerIdentifiers = @[@"labels", @"dots"];
    NSArray *expected = @[@"dots", @"labels"];
    XCTAssertEqualObjects(self.mapView.isolatedCollisionLayerIdentifiers, expected);

    self.mapView.isolatedCollisionLayerIdentifiers = @[];
    XCTAssertEqualObjects(self.mapView.isolatedCollisionLayerIdentifiers, @[]);
}

- (void)testDecksReadBackAndNeedTerrain {
    XCTAssertNil(self.mapView.decks);
    MLNDeckOptions *decks = [[MLNDeckOptions alloc] initWithDetailSourceIdentifier:@"detail"];
    decks.opacity = 0.5;
    decks.palette = @{@"surface": [UIColor colorWithRed:1 green:0 blue:0 alpha:1]};
    self.mapView.decks = decks;
    XCTAssertEqualObjects(self.mapView.decks, decks);
    XCTAssertEqual(self.mapView.decks.opacity, 0.5);
    // No terrain and no detail source: no deck layer.
    XCTAssertNil([self.mapView.style layerWithIdentifier:@"parchment-decks"]);
    self.mapView.decks = nil;
    XCTAssertNil(self.mapView.decks);
}

@end
