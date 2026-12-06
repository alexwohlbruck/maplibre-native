#import <MapLibre.h>
#import <XCTest/XCTest.h>

@interface MLNMapViewShadingTests : XCTestCase
@end

@implementation MLNMapViewShadingTests

- (void)testDefaultsAreTheWebForks {
    MLNShadingOptions *options = [[MLNShadingOptions alloc] init];
    XCTAssertTrue(options.enabled);
    XCTAssertEqual(options.minimumZoomLevel, 14);
    XCTAssertEqualWithAccuracy(options.heightScale, 0.38, 1e-6);
    XCTAssertEqualWithAccuracy(options.shadowOffset.dx, -0.5, 1e-6);
    XCTAssertEqual(options.shadowMapSize, 2048u);
    XCTAssertNil(options.facades);
    XCTAssertEqual(options.lightIntensity, 0);
}

- (void)testShadingReadsBackAndTurnsOff {
    MLNMapView *mapView = [[MLNMapView alloc] initWithFrame:CGRectMake(0, 0, 64, 64)];
    XCTAssertNil(mapView.shading);

    MLNShadingOptions *options = [[MLNShadingOptions alloc] init];
    options.shadowOffset = CGVectorMake(0.6, -0.6);
    options.visibilityPitchFrom = 2;
    options.visibilityPitchTo = 8;
    options.facades = [[MLNFacadeOptions alloc] init];
    options.facades.night = 1;
    options.lightIntensity = 0.6;
    mapView.shading = options;
    XCTAssertEqualObjects(mapView.shading, options);
    XCTAssertEqual(mapView.shading.facades.night, 1);

    mapView.shading = nil;
    XCTAssertNil(mapView.shading);
}

@end
