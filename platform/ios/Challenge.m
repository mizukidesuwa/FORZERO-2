#import <UIKit/UIKit.h>
#import <AVFoundation/AVFoundation.h>
#import <UniformTypeIdentifiers/UniformTypeIdentifiers.h>
#import <objc/runtime.h>
#include <SDL3/SDL_dialog.h>

bool FZOutsideAudio(void) {
    return AVAudioSession.sharedInstance.secondaryAudioShouldBeSilencedHint;
}

// The document picker imports a sandbox copy. Only this copy reaches the
// existing size-limited reader. No persistent security-scoped URL is retained.
@interface FZChallengePicker : NSObject <UIDocumentPickerDelegate>
@property(nonatomic) SDL_DialogFileCallback callback;
@property(nonatomic) void *context;
@end

@implementation FZChallengePicker
- (void)documentPicker:(UIDocumentPickerViewController *)controller didPickDocumentsAtURLs:(NSArray<NSURL *> *)urls {
    const char *list[] = {urls.firstObject.fileSystemRepresentation, NULL};
    self.callback(self.context, list, 0);
}
- (void)documentPickerWasCancelled:(UIDocumentPickerViewController *)controller {
    const char *list[] = {NULL};
    self.callback(self.context, list, 0);
}
@end

static UIViewController *presenter(UIWindow *window) {
    UIViewController *view = window.rootViewController;
    while (view.presentedViewController) view = view.presentedViewController;
    return view;
}

void FZChooseDocument(void *nativeWindow, SDL_DialogFileCallback done, void *context, bool music, bool jsonLines) {
    UIWindow *window = (__bridge UIWindow *)nativeWindow;
    dispatch_async(dispatch_get_main_queue(), ^{
        UIViewController *parent = presenter(window);
        if (!parent || !parent.view.window) { done(context, NULL, 0); return; }
        UIDocumentPickerViewController *picker = [[UIDocumentPickerViewController alloc]
            initForOpeningContentTypes:@[music ? UTTypeMP3 : (jsonLines ? UTTypeData : UTTypeJSON)] asCopy:YES];
        FZChallengePicker *handler = [FZChallengePicker new];
        handler.callback = done;
        handler.context = context;
        picker.delegate = handler;
        objc_setAssociatedObject(picker, @selector(documentPickerWasCancelled:), handler, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
        [parent presentViewController:picker animated:YES completion:nil];
    });
}

bool FZShareChallenge(void *nativeWindow, const char *bytes, size_t count, const char *name) {
    UIWindow *window = (__bridge UIWindow *)nativeWindow;
    if (!window) return false;
    NSURL *dir = [[NSURL fileURLWithPath:NSTemporaryDirectory() isDirectory:YES]
        URLByAppendingPathComponent:NSUUID.UUID.UUIDString isDirectory:YES];
    NSURL *file = [dir URLByAppendingPathComponent:[NSString stringWithUTF8String:name]];
    if (![NSFileManager.defaultManager createDirectoryAtURL:dir withIntermediateDirectories:NO attributes:nil error:nil])
        return false;
    if (![[NSData dataWithBytes:bytes length:count] writeToURL:file atomically:YES]) {
        [NSFileManager.defaultManager removeItemAtURL:dir error:nil];
        return false;
    }
    dispatch_async(dispatch_get_main_queue(), ^{
        UIViewController *parent = presenter(window);
        if (!parent || !parent.view.window) {
            [NSFileManager.defaultManager removeItemAtURL:dir error:nil];
            return;
        }
        UIActivityViewController *picker = [[UIActivityViewController alloc] initWithActivityItems:@[file] applicationActivities:nil];
        picker.popoverPresentationController.sourceView = parent.view;
        picker.popoverPresentationController.sourceRect = CGRectMake(CGRectGetMidX(parent.view.bounds),
            CGRectGetMidY(parent.view.bounds), 1, 1);
        picker.completionWithItemsHandler = ^(UIActivityType type, BOOL complete, NSArray *items, NSError *error) {
            [NSFileManager.defaultManager removeItemAtURL:dir error:nil];
        };
        [parent presentViewController:picker animated:YES completion:nil];
    });
    return true;
}
